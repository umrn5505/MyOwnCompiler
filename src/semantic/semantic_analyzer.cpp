#include "../../include/semantic/semantic_analyzer.hpp"
#include <sstream>

namespace citu {

SemanticAnalyzer::SemanticAnalyzer(ErrorList& errors, const std::string& rootFileName)
    : symtab_(),
      errors_(errors),
      rootFile_(rootFileName),
      suppressNextBlockScope_(false) {}

void SemanticAnalyzer::analyze(ProgramNode* program) {
    if (program != nullptr) {
        program->accept(*this);
    }
}

std::string SemanticAnalyzer::buildFunctionSignature(const FunctionDeclNode& fn) {
    std::ostringstream oss;
    oss << fn.returnType << "(";
    for (size_t i = 0; i < fn.params.size(); ++i) {
        if (i > 0) oss << ",";
        oss << fn.params[i]->typeName;
    }
    oss << ")";
    return oss.str();
}

void SemanticAnalyzer::visitBlockSharedScope(BlockNode& block) {
    bool prev = suppressNextBlockScope_;
    suppressNextBlockScope_ = true;
    block.accept(*this);
    suppressNextBlockScope_ = prev;
}

// ============================================================================
// Program & Top-Level Declarations
// ============================================================================

void SemanticAnalyzer::visit(ProgramNode& node) {
    node.scopeId = symtab_.currentScopeId();
    for (size_t i = 0; i < node.directives.size(); ++i) {
        node.directives[i]->accept(*this);
    }
    for (size_t i = 0; i < node.declarations.size(); ++i) {
        node.declarations[i]->accept(*this);
    }
}

void SemanticAnalyzer::visit(PreprocessorDirectiveNode& node) {
    node.scopeId = symtab_.currentScopeId();
}

void SemanticAnalyzer::visit(StructDeclNode& node) {
    node.scopeId = symtab_.currentScopeId();

    SymbolEntry entry;
    entry.name = node.name;
    entry.category = SymbolCategory::StructType;
    entry.dataType = "struct " + node.name;
    entry.file = node.file.empty() ? rootFile_ : node.file;
    entry.declarationLine = node.line;
    entry.declarationCol = node.column;
    entry.memoryOffset = -1;

    // Enter a dedicated member scope for the struct's fields
    ScopeTable* memberScope = symtab_.enterScope("struct:" + node.name, false);
    int totalStructBytes = 0;
    for (size_t i = 0; i < node.members.size(); ++i) {
        node.members[i]->accept(*this);
    }
    totalStructBytes = memberScope->frameSize();
    symtab_.exitScope();

    entry.memberScope = memberScope;
    entry.byteSize = totalStructBytes;

    if (!symtab_.insert(entry)) {
        errors_.reportSemanticError(entry.file, node.line, node.column,
                                    "redeclaration of struct '" + node.name + "'");
    } else {
        node.symbol = symtab_.lookupLocal(node.name);
    }
}

void SemanticAnalyzer::visit(ParamNode& node) {
    node.scopeId = symtab_.currentScopeId();
    node.resolvedType = node.typeName;

    int elemSize = symtab_.typeSizeInBytes(node.typeName);
    int totalBytes = elemSize;
    for (size_t i = 0; i < node.arrayDims.size(); ++i) {
        totalBytes *= node.arrayDims[i];
    }

    SymbolEntry entry;
    entry.name = node.name;
    entry.category = SymbolCategory::Parameter;
    entry.dataType = node.typeName;
    entry.dimensions = node.arrayDims;
    entry.isConst = node.isConst;
    entry.isStatic = false;
    entry.file = node.file.empty() ? rootFile_ : node.file;
    entry.declarationLine = node.line;
    entry.declarationCol = node.column;
    entry.byteSize = totalBytes;
    entry.memoryOffset = symtab_.allocateFrameOffset(totalBytes);

    if (!symtab_.insert(entry)) {
        errors_.reportSemanticError(entry.file, node.line, node.column,
                                    "duplicate parameter name '" + node.name + "'");
    } else {
        node.symbol = symtab_.lookupLocal(node.name);
    }
}

void SemanticAnalyzer::visit(FunctionDeclNode& node) {
    node.scopeId = symtab_.currentScopeId();
    node.resolvedType = node.returnType;

    std::string file = node.file.empty() ? rootFile_ : node.file;
    SymbolEntry* existing = symtab_.lookupLocal(node.name);

    if (existing != nullptr) {
        // Allow a definition to fulfill an earlier prototype with matching signature
        if (existing->category == SymbolCategory::Function &&
            existing->isPrototype && !node.isPrototype) {
            existing->isPrototype = false;
            existing->declarationLine = node.line;
            existing->declarationCol = node.column;
            node.symbol = existing;
        } else {
            errors_.reportSemanticError(file, node.line, node.column,
                                        "redeclaration of function '" + node.name + "'");
        }
    } else {
        SymbolEntry fnEntry;
        fnEntry.name = node.name;
        fnEntry.category = SymbolCategory::Function;
        fnEntry.dataType = buildFunctionSignature(node);
        fnEntry.returnType = node.returnType;
        for (size_t i = 0; i < node.params.size(); ++i) {
            fnEntry.paramTypes.push_back(node.params[i]->typeName);
        }
        fnEntry.isPrototype = node.isPrototype;
        fnEntry.file = file;
        fnEntry.declarationLine = node.line;
        fnEntry.declarationCol = node.column;
        fnEntry.memoryOffset = -1;
        fnEntry.byteSize = 0;

        symtab_.insert(fnEntry);
        node.symbol = symtab_.lookupLocal(node.name);
    }

    // Prototypes (e.g., in io.citu) do not open a body scope per Spec Section 4.4
    if (node.isPrototype || node.body == nullptr) {
        return;
    }

    // Function parameters share a scope with the function body per Spec Section 3.3
    symtab_.enterScope(node.name, true);
    for (size_t i = 0; i < node.params.size(); ++i) {
        node.params[i]->accept(*this);
    }
    visitBlockSharedScope(*node.body);
    symtab_.exitScope();
}

// ============================================================================
// Blocks & Variable / Array Declarations
// ============================================================================

void SemanticAnalyzer::visit(BlockNode& node) {
    bool openedNewScope = false;
    if (suppressNextBlockScope_) {
        suppressNextBlockScope_ = false;
    } else {
        symtab_.enterScope("block@" + std::to_string(node.line), false);
        openedNewScope = true;
    }

    node.scopeId = symtab_.currentScopeId();
    for (size_t i = 0; i < node.statements.size(); ++i) {
        node.statements[i]->accept(*this);
    }

    if (openedNewScope) {
        symtab_.exitScope();
    }
}

void SemanticAnalyzer::visit(VarDeclNode& node) {
    node.scopeId = symtab_.currentScopeId();

    if (node.initializer != nullptr) {
        node.initializer->accept(*this);
    }

    std::string effectiveType = node.typeName;
    if (node.isAuto && node.initializer != nullptr && !node.initializer->resolvedType.empty()) {
        effectiveType = node.initializer->resolvedType;
    }
    node.resolvedType = effectiveType;

    int byteSize = symtab_.typeSizeInBytes(effectiveType);
    int offset = -1;
    // Static variables and global variables live in .data, not on the stack frame
    bool isGlobal = (symtab_.currentScope() == symtab_.globalScope());
    if (!node.isStatic && !isGlobal) {
        offset = symtab_.allocateFrameOffset(byteSize);
    }

    SymbolEntry entry;
    entry.name = node.name;
    entry.category = SymbolCategory::Variable;
    entry.dataType = effectiveType;
    entry.isConst = node.isConst;
    entry.isStatic = node.isStatic;
    entry.file = node.file.empty() ? rootFile_ : node.file;
    entry.declarationLine = node.line;
    entry.declarationCol = node.column;
    entry.byteSize = byteSize;
    entry.memoryOffset = offset;

    if (!symtab_.insert(entry)) {
        errors_.reportSemanticError(entry.file, node.line, node.column,
                                    "redeclaration of variable '" + node.name +
                                    "' in the same scope");
    } else {
        node.symbol = symtab_.lookupLocal(node.name);
    }
}

void SemanticAnalyzer::visit(ArrayDeclNode& node) {
    node.scopeId = symtab_.currentScopeId();
    node.resolvedType = node.typeName;

    int elemSize = symtab_.typeSizeInBytes(node.typeName);
    int totalBytes = elemSize;
    for (size_t i = 0; i < node.dims.size(); ++i) {
        totalBytes *= node.dims[i];
    }

    int offset = -1;
    bool isGlobal = (symtab_.currentScope() == symtab_.globalScope());
    if (!node.isStatic && !isGlobal) {
        offset = symtab_.allocateFrameOffset(totalBytes);
    }

    SymbolEntry entry;
    entry.name = node.name;
    entry.category = SymbolCategory::Array;
    entry.dataType = node.typeName;
    entry.dimensions = node.dims;
    entry.isConst = false;
    entry.isStatic = node.isStatic;
    entry.file = node.file.empty() ? rootFile_ : node.file;
    entry.declarationLine = node.line;
    entry.declarationCol = node.column;
    entry.byteSize = totalBytes;
    entry.memoryOffset = offset;

    if (!symtab_.insert(entry)) {
        errors_.reportSemanticError(entry.file, node.line, node.column,
                                    "redeclaration of array '" + node.name +
                                    "' in the same scope");
    } else {
        node.symbol = symtab_.lookupLocal(node.name);
    }
}

// ============================================================================
// Statements & Control Flow Scope Management
// ============================================================================

void SemanticAnalyzer::visit(AssignStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (node.target != nullptr) node.target->accept(*this);
    if (node.value != nullptr)  node.value->accept(*this);
}

void SemanticAnalyzer::visit(IfStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (node.condition != nullptr) node.condition->accept(*this);
    if (node.thenBlock != nullptr) {
        symtab_.enterScope("if@" + std::to_string(node.line), false);
        visitBlockSharedScope(*node.thenBlock);
        symtab_.exitScope();
    }
    for (size_t i = 0; i < node.elseIfBranches.size(); ++i) {
        ElseIfBranch* branch = node.elseIfBranches[i];
        if (branch->condition != nullptr) branch->condition->accept(*this);
        if (branch->block != nullptr) {
            symtab_.enterScope("elseif@" + std::to_string(branch->line), false);
            visitBlockSharedScope(*branch->block);
            symtab_.exitScope();
        }
    }
    if (node.elseBlock != nullptr) {
        symtab_.enterScope("else@" + std::to_string(node.elseBlock->line), false);
        visitBlockSharedScope(*node.elseBlock);
        symtab_.exitScope();
    }
}

void SemanticAnalyzer::visit(WhileStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (node.condition != nullptr) node.condition->accept(*this);
    if (node.body != nullptr) {
        symtab_.enterScope("while@" + std::to_string(node.line), false);
        visitBlockSharedScope(*node.body);
        symtab_.exitScope();
    }
}

void SemanticAnalyzer::visit(ForStmtNode& node) {
    // Loop variable declared in 'for' header shares a scope with the loop body per Spec Section 3.3
    symtab_.enterScope("for@" + std::to_string(node.line), false);
    node.scopeId = symtab_.currentScopeId();

    if (node.initStmt != nullptr)   node.initStmt->accept(*this);
    if (node.condition != nullptr)  node.condition->accept(*this);
    if (node.updateStmt != nullptr) node.updateStmt->accept(*this);
    if (node.body != nullptr) {
        visitBlockSharedScope(*node.body);
    }

    symtab_.exitScope();
}

void SemanticAnalyzer::visit(CaseNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (node.body != nullptr) {
        symtab_.enterScope("case@" + std::to_string(node.line), false);
        visitBlockSharedScope(*node.body);
        symtab_.exitScope();
    }
}

void SemanticAnalyzer::visit(SwitchStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (node.condition != nullptr) node.condition->accept(*this);
    for (size_t i = 0; i < node.cases.size(); ++i) {
        node.cases[i]->accept(*this);
    }
    if (node.defaultBlock != nullptr) {
        symtab_.enterScope("default@" + std::to_string(node.defaultBlock->line), false);
        visitBlockSharedScope(*node.defaultBlock);
        symtab_.exitScope();
    }
}

void SemanticAnalyzer::visit(ReturnStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (node.value != nullptr) node.value->accept(*this);
}

void SemanticAnalyzer::visit(BreakStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
}

void SemanticAnalyzer::visit(ContinueStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
}

void SemanticAnalyzer::visit(IOStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    for (size_t i = 0; i < node.printArgs.size(); ++i) {
        node.printArgs[i]->accept(*this);
    }
    if (node.inputTarget != nullptr) {
        node.inputTarget->accept(*this);
    }
}

// ============================================================================
// Expression Traversal Skeleton (Expanded in Sub-Phases 4.2 & 4.3)
// ============================================================================

void SemanticAnalyzer::visit(FuncCallNode& node) {
    node.scopeId = symtab_.currentScopeId();
    SymbolEntry* sym = symtab_.lookup(node.calleeName);
    if (sym != nullptr) {
        node.symbol = sym;
        node.resolvedType = sym->returnType;
    }
    for (size_t i = 0; i < node.args.size(); ++i) {
        node.args[i]->accept(*this);
    }
}

void SemanticAnalyzer::visit(LValueNode& node) {
    node.scopeId = symtab_.currentScopeId();
    SymbolEntry* sym = symtab_.lookup(node.baseName);
    if (sym != nullptr) {
        node.symbol = sym;
        node.resolvedType = sym->dataType;
    }
    for (size_t i = 0; i < node.indices.size(); ++i) {
        node.indices[i]->accept(*this);
    }
}

void SemanticAnalyzer::visit(BinaryExprNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (node.left != nullptr)  node.left->accept(*this);
    if (node.right != nullptr) node.right->accept(*this);
}

void SemanticAnalyzer::visit(UnaryExprNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (node.operand != nullptr) node.operand->accept(*this);
}

void SemanticAnalyzer::visit(LiteralNode& node) {
    node.scopeId = symtab_.currentScopeId();
    node.isConstantExpr = true;
    node.constValText = node.valueText;
    switch (node.kind) {
        case LiteralKind::Int:    node.resolvedType = "int";    break;
        case LiteralKind::Float:  node.resolvedType = "float";  break;
        case LiteralKind::Char:   node.resolvedType = "char";   break;
        case LiteralKind::String: node.resolvedType = "string"; break;
        case LiteralKind::Bool:   node.resolvedType = "bool";   break;
    }
}

void SemanticAnalyzer::visit(IdentifierExprNode& node) {
    node.scopeId = symtab_.currentScopeId();
    SymbolEntry* sym = symtab_.lookup(node.name);
    if (sym != nullptr) {
        node.symbol = sym;
        node.resolvedType = sym->dataType;
    }
}

void SemanticAnalyzer::visit(ArrayAccessExprNode& node) {
    node.scopeId = symtab_.currentScopeId();
    SymbolEntry* sym = symtab_.lookup(node.arrayName);
    if (sym != nullptr) {
        node.symbol = sym;
        node.resolvedType = sym->dataType;
    }
    for (size_t i = 0; i < node.indices.size(); ++i) {
        node.indices[i]->accept(*this);
    }
}

void SemanticAnalyzer::visit(MemberAccessExprNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (node.object != nullptr) node.object->accept(*this);
}

} // namespace citu

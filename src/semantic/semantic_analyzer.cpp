#include "../../include/semantic/semantic_analyzer.hpp"
#include <cstdlib>
#include <sstream>

namespace citu {

SemanticAnalyzer::SemanticAnalyzer(ErrorList& errors, const std::string& rootFileName)
    : symtab_(),
      errors_(errors),
      rootFile_(rootFileName),
      suppressNextBlockScope_(false),
      currentStructName_(""),
      currentFunctionName_(""),
      currentFunctionReturnType_(""),
      loopDepth_(0),
      switchDepth_(0) {}

void SemanticAnalyzer::analyze(ProgramNode* program) {
    if (program != nullptr) {
        program->accept(*this);
    }
}

std::string SemanticAnalyzer::fileForNode(const ASTNode& node) const {
    return node.file.empty() ? rootFile_ : node.file;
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
// Sub-Phase 4.2 Type Resolution & Compatibility Helpers
// ============================================================================

bool SemanticAnalyzer::isErrorType(const std::string& t) {
    return t.empty() || t == "error";
}

bool SemanticAnalyzer::isPrimitiveType(const std::string& t) {
    return t == "int" || t == "float" || t == "char" || t == "bool" || t == "string";
}

bool SemanticAnalyzer::isNumericType(const std::string& t) {
    return t == "int" || t == "float" || t == "char";
}

std::string SemanticAnalyzer::promoteNumericTypes(const std::string& lhs, const std::string& rhs) {
    if (!isNumericType(lhs) || !isNumericType(rhs)) {
        return "error";
    }
    if (lhs == "float" || rhs == "float") {
        return "float";
    }
    return "int";
}

bool SemanticAnalyzer::isAssignmentCompatible(const std::string& targetType,
                                              const std::string& valueType) {
    if (isErrorType(targetType) || isErrorType(valueType)) {
        return true;
    }
    if (targetType == "void" || valueType == "void") {
        return false;
    }
    if (targetType == valueType) {
        return true;
    }
    // Allowed implicit widenings per Spec Section B.6: char -> int, int/char -> float
    if (targetType == "int" && valueType == "char") {
        return true;
    }
    if (targetType == "float" && (valueType == "int" || valueType == "char")) {
        return true;
    }
    return false;
}

bool SemanticAnalyzer::isEqualityComparable(const std::string& lhs, const std::string& rhs) {
    if (isErrorType(lhs) || isErrorType(rhs)) {
        return true;
    }
    if (lhs == "void" || rhs == "void") {
        return false;
    }
    if (lhs == rhs) {
        return true;
    }
    if (isNumericType(lhs) && isNumericType(rhs)) {
        return true;
    }
    return false;
}

bool SemanticAnalyzer::isKnownTypeName(const std::string& typeName) const {
    if (isPrimitiveType(typeName)) {
        return true;
    }
    if (symtab_.globalScope() != nullptr) {
        const SymbolEntry* sym = symtab_.globalScope()->lookupLocal(typeName);
        if (sym != nullptr && sym->category == SymbolCategory::StructType) {
            return true;
        }
    }
    return false;
}

// ============================================================================
// Sub-Phase 4.3 Array, Struct & Const Helpers
// ============================================================================

bool SemanticAnalyzer::tryEvalConstInt(const ExprNode* expr, int& outValue) {
    if (expr == nullptr) return false;

    if (const auto* lit = dynamic_cast<const LiteralNode*>(expr)) {
        if (lit->kind == LiteralKind::Int) {
            outValue = std::atoi(lit->valueText.c_str());
            return true;
        }
        return false;
    }

    if (const auto* un = dynamic_cast<const UnaryExprNode*>(expr)) {
        if (un->op == "-") {
            int inner = 0;
            if (tryEvalConstInt(un->operand, inner)) {
                outValue = -inner;
                return true;
            }
        }
        return false;
    }

    return false;
}

bool SemanticAnalyzer::validateArrayIndexing(const SymbolEntry* sym,
                                             const NodeList<ExprNode*>& indices,
                                             const ASTNode& site) {
    if (sym == nullptr) return false;
    std::string file = fileForNode(site);

    bool isArraySym = (sym->category == SymbolCategory::Array || !sym->dimensions.empty());
    if (!isArraySym) {
        errors_.reportSemanticError(file, site.line, site.column,
                                    "'" + sym->name + "' is not an array and cannot be indexed");
        return false;
    }

    bool valid = true;
    if (indices.size() != sym->dimensions.size()) {
        errors_.reportSemanticError(
            file, site.line, site.column,
            "array '" + sym->name + "' expects " + std::to_string(sym->dimensions.size()) +
            " dimension index(es), but " + std::to_string(indices.size()) + " were provided");
        valid = false;
    }

    for (size_t i = 0; i < indices.size(); ++i) {
        const ExprNode* idxExpr = indices[i];
        if (idxExpr == nullptr) continue;

        const std::string& idxType = idxExpr->resolvedType;
        if (!isErrorType(idxType) && idxType != "int") {
            errors_.reportSemanticError(
                file, idxExpr->line, idxExpr->column,
                "array index " + std::to_string(i) + " for '" + sym->name +
                "' must have type 'int', got '" + idxType + "'");
            valid = false;
            continue;
        }

        if (i < sym->dimensions.size()) {
            int constIdx = 0;
            if (tryEvalConstInt(idxExpr, constIdx)) {
                int dimSize = sym->dimensions[i];
                if (constIdx < 0 || constIdx >= dimSize) {
                    errors_.reportSemanticError(
                        file, idxExpr->line, idxExpr->column,
                        "array index " + std::to_string(constIdx) +
                        " out of bounds for dimension " + std::to_string(i) +
                        " of '" + sym->name + "' (valid range: 0.." +
                        std::to_string(dimSize - 1) + ")");
                    valid = false;
                }
            }
        }
    }

    return valid;
}

SymbolEntry* SemanticAnalyzer::resolveStructMember(const std::string& objType,
                                                   const std::string& memberName,
                                                   const ASTNode& site) {
    if (isErrorType(objType)) return nullptr;
    std::string file = fileForNode(site);

    SymbolEntry* stSym = (symtab_.globalScope() != nullptr)
                             ? symtab_.globalScope()->lookupLocal(objType)
                             : nullptr;
    if (stSym == nullptr || stSym->category != SymbolCategory::StructType ||
        stSym->memberScope == nullptr) {
        errors_.reportSemanticError(
            file, site.line, site.column,
            "cannot access member '" + memberName + "' on non-struct type '" + objType + "'");
        return nullptr;
    }

    SymbolEntry* memSym = stSym->memberScope->lookupLocal(memberName);
    if (memSym == nullptr) {
        errors_.reportSemanticError(
            file, site.line, site.column,
            "struct '" + objType + "' has no member named '" + memberName + "'");
        return nullptr;
    }

    memSym->isReferenced = true;
    return memSym;
}

// ============================================================================
// Sub-Phase 4.4 Control Flow & Post-Pass Verification Helpers
// ============================================================================

void SemanticAnalyzer::requireBoolCondition(const ExprNode* cond,
                                            const std::string& constructName,
                                            const ASTNode& site) {
    if (cond == nullptr) return;
    const std::string& condType = cond->resolvedType;
    if (!isErrorType(condType) && condType != "bool") {
        errors_.reportSemanticError(
            fileForNode(site), cond->line > 0 ? cond->line : site.line,
            cond->column > 0 ? cond->column : site.column,
            constructName + " condition must evaluate to 'bool', got '" + condType + "'");
    }
}

bool SemanticAnalyzer::stmtGuaranteesReturn(const ASTNode* stmt) {
    if (stmt == nullptr) return false;
    if (dynamic_cast<const ReturnStmtNode*>(stmt) != nullptr) {
        return true;
    }
    if (const auto* blk = dynamic_cast<const BlockNode*>(stmt)) {
        return blockGuaranteesReturn(blk);
    }
    if (const auto* ifNode = dynamic_cast<const IfStmtNode*>(stmt)) {
        if (ifNode->elseBlock == nullptr) return false;
        if (!blockGuaranteesReturn(ifNode->thenBlock)) return false;
        for (size_t i = 0; i < ifNode->elseIfBranches.size(); ++i) {
            if (!blockGuaranteesReturn(ifNode->elseIfBranches[i]->block)) {
                return false;
            }
        }
        return blockGuaranteesReturn(ifNode->elseBlock);
    }
    if (const auto* swNode = dynamic_cast<const SwitchStmtNode*>(stmt)) {
        if (swNode->defaultBlock == nullptr) return false;
        for (size_t i = 0; i < swNode->cases.size(); ++i) {
            if (!blockGuaranteesReturn(swNode->cases[i]->body)) {
                return false;
            }
        }
        return blockGuaranteesReturn(swNode->defaultBlock);
    }
    return false;
}

bool SemanticAnalyzer::blockGuaranteesReturn(const BlockNode* block) {
    if (block == nullptr) return false;
    for (size_t i = 0; i < block->statements.size(); ++i) {
        if (stmtGuaranteesReturn(block->statements[i])) {
            return true;
        }
    }
    return false;
}

void SemanticAnalyzer::checkEntryPoint(const ProgramNode& program) {
    SymbolEntry* mainSym = (symtab_.globalScope() != nullptr)
                               ? symtab_.globalScope()->lookupLocal("main")
                               : nullptr;
    if (mainSym == nullptr || mainSym->category != SymbolCategory::Function ||
        mainSym->isPrototype) {
        errors_.reportSemanticError(
            fileForNode(program), 1, 1,
            "program must define entry point function 'int main()'");
        return;
    }
    if (mainSym->returnType != "int" || !mainSym->paramTypes.empty()) {
        errors_.reportSemanticError(
            mainSym->file, mainSym->declarationLine, mainSym->declarationCol,
            "entry point 'main' must have signature 'int main()', found '" +
            mainSym->dataType + "'");
    }
}

void SemanticAnalyzer::checkUnusedConstants() {
    const NodeList<ScopeTable*>& scopes = symtab_.allScopes();
    for (size_t s = 0; s < scopes.size(); ++s) {
        const ScopeTable* sc = scopes[s];
        const NodeList<std::string>& order = sc->insertionOrder();
        for (size_t i = 0; i < order.size(); ++i) {
            const SymbolEntry* e = sc->lookupLocal(order[i]);
            if (e != nullptr && e->category == SymbolCategory::Variable &&
                e->isConst && !e->isReferenced) {
                errors_.reportSemanticWarning(
                    e->file, e->declarationLine, e->declarationCol,
                    "constant '" + e->name + "' is declared but never used");
            }
        }
    }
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

    // Sub-Phase 4.4 post-traversal checks
    checkEntryPoint(node);
    checkUnusedConstants();
}

void SemanticAnalyzer::visit(PreprocessorDirectiveNode& node) {
    node.scopeId = symtab_.currentScopeId();
}

void SemanticAnalyzer::visit(StructDeclNode& node) {
    node.scopeId = symtab_.currentScopeId();
    std::string file = fileForNode(node);

    SymbolEntry entry;
    entry.name = node.name;
    entry.category = SymbolCategory::StructType;
    entry.dataType = "struct " + node.name;
    entry.file = file;
    entry.declarationLine = node.line;
    entry.declarationCol = node.column;
    entry.memoryOffset = -1;

    ScopeTable* memberScope = symtab_.enterScope("struct:" + node.name, false);
    std::string prevStruct = currentStructName_;
    currentStructName_ = node.name;
    for (size_t i = 0; i < node.members.size(); ++i) {
        node.members[i]->accept(*this);
    }
    currentStructName_ = prevStruct;
    int totalStructBytes = memberScope->frameSize();
    symtab_.exitScope();

    entry.memberScope = memberScope;
    entry.byteSize = totalStructBytes;

    if (!symtab_.insert(entry)) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "redeclaration of struct '" + node.name + "'");
    } else {
        node.symbol = symtab_.lookupLocal(node.name);
    }
}

void SemanticAnalyzer::visit(ParamNode& node) {
    node.scopeId = symtab_.currentScopeId();
    node.resolvedType = node.typeName;

    std::string file = fileForNode(node);
    if (!isKnownTypeName(node.typeName)) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "unknown parameter type '" + node.typeName + "'");
    }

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
    entry.file = file;
    entry.declarationLine = node.line;
    entry.declarationCol = node.column;
    entry.byteSize = totalBytes;
    entry.memoryOffset = symtab_.allocateFrameOffset(totalBytes);

    if (!symtab_.insert(entry)) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "duplicate parameter name '" + node.name + "'");
    } else {
        node.symbol = symtab_.lookupLocal(node.name);
    }
}

void SemanticAnalyzer::visit(FunctionDeclNode& node) {
    node.scopeId = symtab_.currentScopeId();
    node.resolvedType = node.returnType;

    std::string file = fileForNode(node);
    if (node.returnType != "void" && !isKnownTypeName(node.returnType)) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "unknown return type '" + node.returnType +
                                    "' for function '" + node.name + "'");
    }

    SymbolEntry* existing = symtab_.lookupLocal(node.name);

    if (existing != nullptr) {
        std::string newSig = buildFunctionSignature(node);
        if (existing->category == SymbolCategory::Function &&
            existing->isPrototype && !node.isPrototype &&
            existing->dataType == newSig) {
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

    if (node.isPrototype || node.body == nullptr) {
        return;
    }

    std::string prevFnName = currentFunctionName_;
    std::string prevFnRet = currentFunctionReturnType_;
    currentFunctionName_ = node.name;
    currentFunctionReturnType_ = node.returnType;

    symtab_.enterScope(node.name, true);
    for (size_t i = 0; i < node.params.size(); ++i) {
        node.params[i]->accept(*this);
    }
    visitBlockSharedScope(*node.body);
    symtab_.exitScope();

    // Sub-Phase 4.4: Non-void functions must return a value on every execution path
    if (node.returnType != "void" && !blockGuaranteesReturn(node.body)) {
        errors_.reportSemanticError(
            file, node.line, node.column,
            "non-void function '" + node.name +
            "' may reach end of body without returning a value of type '" +
            node.returnType + "'");
    }

    currentFunctionName_ = prevFnName;
    currentFunctionReturnType_ = prevFnRet;
}

// ============================================================================
// Blocks, Variable Declarations, Arrays & Struct Members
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
    std::string file = fileForNode(node);
    bool inStruct = !currentStructName_.empty();

    if (node.isConst && node.initializer == nullptr) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "const variable '" + node.name +
                                    "' must be initialized at declaration");
    }

    std::string initType = "";
    if (node.initializer != nullptr) {
        node.initializer->accept(*this);
        initType = node.initializer->resolvedType;
    }

    if (node.isStatic && node.initializer != nullptr && !node.initializer->isConstantExpr) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "static variable '" + node.name +
                                    "' initializer must be a compile-time constant");
    }

    std::string effectiveType = node.typeName;
    if (node.isAuto) {
        if (node.initializer == nullptr || isErrorType(initType)) {
            effectiveType = "error";
        } else if (initType == "void") {
            errors_.reportSemanticError(file, node.line, node.column,
                                        "cannot infer 'auto' type for variable '" + node.name +
                                        "' from a 'void' expression");
            effectiveType = "error";
        } else {
            effectiveType = initType;
        }
    } else {
        if (inStruct && node.typeName == currentStructName_) {
            errors_.reportSemanticError(file, node.line, node.column,
                                        "struct '" + currentStructName_ +
                                        "' cannot contain itself by value (member '" +
                                        node.name + "')");
            effectiveType = "error";
        } else if (!isKnownTypeName(node.typeName)) {
            errors_.reportSemanticError(file, node.line, node.column,
                                        "unknown data type '" + node.typeName +
                                        "' in declaration of '" + node.name + "'");
            effectiveType = "error";
        } else if (node.initializer != nullptr && !isErrorType(initType)) {
            if (!isAssignmentCompatible(node.typeName, initType)) {
                errors_.reportSemanticError(
                    file, node.line, node.column,
                    "type mismatch in initialization of '" + node.name +
                    "': cannot initialize '" + node.typeName + "' with expression of type '" +
                    initType + "'");
            }
        }
    }

    node.resolvedType = effectiveType;

    int byteSize = isErrorType(effectiveType) ? 4 : symtab_.typeSizeInBytes(effectiveType);
    int offset = -1;
    std::string storageLabel = "";
    bool isGlobal = (symtab_.currentScope() == symtab_.globalScope());
    if (inStruct) {
        offset = symtab_.currentScope()->allocateOffset(byteSize);
    } else if (node.isStatic && !currentFunctionName_.empty()) {
        storageLabel = ".data:" + currentFunctionName_ + "." + node.name;
    } else if (isGlobal) {
        storageLabel = ".data:" + node.name;
    } else {
        offset = symtab_.allocateFrameOffset(byteSize);
    }

    SymbolEntry entry;
    entry.name = node.name;
    entry.category = inStruct ? SymbolCategory::Member : SymbolCategory::Variable;
    entry.dataType = isErrorType(effectiveType) ? "int" : effectiveType;
    entry.isConst = node.isConst;
    entry.isStatic = node.isStatic;
    entry.file = file;
    entry.declarationLine = node.line;
    entry.declarationCol = node.column;
    entry.byteSize = byteSize;
    entry.memoryOffset = offset;
    entry.storageLabel = storageLabel;

    if (!symtab_.insert(entry)) {
        if (inStruct) {
            errors_.reportSemanticError(file, node.line, node.column,
                                        "duplicate member '" + node.name +
                                        "' in struct '" + currentStructName_ + "'");
        } else {
            errors_.reportSemanticError(file, node.line, node.column,
                                        "redeclaration of variable '" + node.name +
                                        "' in the same scope");
        }
    } else {
        node.symbol = symtab_.lookupLocal(node.name);
    }
}

void SemanticAnalyzer::visit(ArrayDeclNode& node) {
    node.scopeId = symtab_.currentScopeId();
    node.resolvedType = node.typeName;
    std::string file = fileForNode(node);
    bool inStruct = !currentStructName_.empty();

    if (inStruct && node.typeName == currentStructName_) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "struct '" + currentStructName_ +
                                    "' cannot contain an array of itself by value (member '" +
                                    node.name + "')");
    } else if (!isKnownTypeName(node.typeName)) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "unknown element type '" + node.typeName +
                                    "' for array '" + node.name + "'");
    }

    int elemSize = symtab_.typeSizeInBytes(node.typeName);
    int totalBytes = elemSize;
    for (size_t i = 0; i < node.dims.size(); ++i) {
        if (node.dims[i] <= 0) {
            errors_.reportSemanticError(file, node.line, node.column,
                                        "array '" + node.name + "' dimension " +
                                        std::to_string(i) + " must be positive");
        } else {
            totalBytes *= node.dims[i];
        }
    }

    int offset = -1;
    std::string storageLabel = "";
    bool isGlobal = (symtab_.currentScope() == symtab_.globalScope());
    if (inStruct) {
        offset = symtab_.currentScope()->allocateOffset(totalBytes);
    } else if (node.isStatic && !currentFunctionName_.empty()) {
        storageLabel = ".data:" + currentFunctionName_ + "." + node.name;
    } else if (isGlobal) {
        storageLabel = ".data:" + node.name;
    } else {
        offset = symtab_.allocateFrameOffset(totalBytes);
    }

    SymbolEntry entry;
    entry.name = node.name;
    entry.category = inStruct ? SymbolCategory::Member : SymbolCategory::Array;
    entry.dataType = node.typeName;
    entry.dimensions = node.dims;
    entry.isConst = false;
    entry.isStatic = node.isStatic;
    entry.file = file;
    entry.declarationLine = node.line;
    entry.declarationCol = node.column;
    entry.byteSize = totalBytes;
    entry.memoryOffset = offset;
    entry.storageLabel = storageLabel;

    if (!symtab_.insert(entry)) {
        if (inStruct) {
            errors_.reportSemanticError(file, node.line, node.column,
                                        "duplicate member '" + node.name +
                                        "' in struct '" + currentStructName_ + "'");
        } else {
            errors_.reportSemanticError(file, node.line, node.column,
                                        "redeclaration of array '" + node.name +
                                        "' in the same scope");
        }
    } else {
        node.symbol = symtab_.lookupLocal(node.name);
    }
}

// ============================================================================
// Assignments & Control Flow Validation (Sub-Phase 4.4)
// ============================================================================

void SemanticAnalyzer::visit(AssignStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    std::string file = fileForNode(node);

    if (node.target != nullptr) {
        node.target->accept(*this);
    }
    if (node.value != nullptr) {
        node.value->accept(*this);
    }

    if (node.target == nullptr) return;
    const std::string& targetType = node.target->resolvedType;
    if (isErrorType(targetType)) return;

    SymbolEntry* baseSym = symtab_.lookup(node.target->baseName);
    bool isTargetConst = (baseSym != nullptr && baseSym->isConst) ||
                         (node.target->symbol != nullptr && node.target->symbol->isConst);
    if (isTargetConst) {
        errors_.reportSemanticError(
            file, node.line, node.column,
            "cannot modify const variable '" + node.target->baseName + "'");
        node.resolvedType = "error";
        return;
    }

    if (node.op == "++" || node.op == "--") {
        if (!isNumericType(targetType)) {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "operator '" + node.op + "' requires a numeric variable, but '" +
                node.target->baseName + "' has type '" + targetType + "'");
        }
        node.resolvedType = targetType;
        return;
    }

    if (node.value == nullptr) return;
    const std::string& valueType = node.value->resolvedType;
    if (isErrorType(valueType)) return;

    if (node.op == "+=" || node.op == "-=") {
        if (!isNumericType(targetType) || !isNumericType(valueType)) {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "compound assignment '" + node.op +
                "' requires numeric operands, got '" + targetType + "' and '" + valueType + "'");
            node.resolvedType = "error";
            return;
        }
        std::string promoted = promoteNumericTypes(targetType, valueType);
        if (!isAssignmentCompatible(targetType, promoted)) {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "type mismatch in '" + node.op + "': cannot assign '" +
                promoted + "' result to target of type '" + targetType + "'");
            node.resolvedType = "error";
            return;
        }
        node.resolvedType = targetType;
        return;
    }

    if (!isAssignmentCompatible(targetType, valueType)) {
        errors_.reportSemanticError(
            file, node.line, node.column,
            "type mismatch in assignment to '" + node.target->baseName +
            "': cannot assign expression of type '" + valueType +
            "' to target of type '" + targetType + "'");
        node.resolvedType = "error";
        return;
    }

    node.resolvedType = targetType;
}

void SemanticAnalyzer::visit(IfStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (node.condition != nullptr) {
        node.condition->accept(*this);
        requireBoolCondition(node.condition, "'if'", node);
    }
    if (node.thenBlock != nullptr) {
        symtab_.enterScope("if@" + std::to_string(node.line), false);
        visitBlockSharedScope(*node.thenBlock);
        symtab_.exitScope();
    }
    for (size_t i = 0; i < node.elseIfBranches.size(); ++i) {
        ElseIfBranch* branch = node.elseIfBranches[i];
        if (branch->condition != nullptr) {
            branch->condition->accept(*this);
            requireBoolCondition(branch->condition, "'else if'", node);
        }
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
    if (node.condition != nullptr) {
        node.condition->accept(*this);
        requireBoolCondition(node.condition, "'while'", node);
    }
    if (node.body != nullptr) {
        ++loopDepth_;
        symtab_.enterScope("while@" + std::to_string(node.line), false);
        visitBlockSharedScope(*node.body);
        symtab_.exitScope();
        --loopDepth_;
    }
}

void SemanticAnalyzer::visit(ForStmtNode& node) {
    symtab_.enterScope("for@" + std::to_string(node.line), false);
    node.scopeId = symtab_.currentScopeId();

    if (node.initStmt != nullptr) node.initStmt->accept(*this);
    if (node.condition != nullptr) {
        node.condition->accept(*this);
        requireBoolCondition(node.condition, "'for'", node);
    }
    if (node.updateStmt != nullptr) node.updateStmt->accept(*this);

    if (node.body != nullptr) {
        ++loopDepth_;
        visitBlockSharedScope(*node.body);
        --loopDepth_;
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
    std::string file = fileForNode(node);

    std::string swType = "";
    if (node.condition != nullptr) {
        node.condition->accept(*this);
        swType = node.condition->resolvedType;
        if (!isErrorType(swType) && swType != "int" && swType != "char") {
            errors_.reportSemanticError(
                file, node.condition->line, node.condition->column,
                "'switch' expression must have type 'int' or 'char', got '" + swType + "'");
        }
    }

    ++switchDepth_;
    NodeList<std::string> seenLabels;
    for (size_t i = 0; i < node.cases.size(); ++i) {
        CaseNode* c = node.cases[i];
        bool isCharLbl = (!c->labelText.empty() && c->labelText[0] == '\'');
        std::string lblType = isCharLbl ? "char" : "int";

        if (!isErrorType(swType) && (swType == "int" || swType == "char") && lblType != swType) {
            errors_.reportSemanticError(
                file, c->line, c->column,
                "case label " + c->labelText + " has type '" + lblType +
                "', which does not match switch expression type '" + swType + "'");
        }

        // Duplicate case label check
        bool duplicate = false;
        for (size_t j = 0; j < seenLabels.size(); ++j) {
            if (seenLabels[j] == c->labelText) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            errors_.reportSemanticError(
                file, c->line, c->column,
                "duplicate case label " + c->labelText + " in switch statement");
        } else {
            seenLabels.push_back(c->labelText);
        }

        c->accept(*this);
    }

    if (node.defaultBlock != nullptr) {
        symtab_.enterScope("default@" + std::to_string(node.defaultBlock->line), false);
        visitBlockSharedScope(*node.defaultBlock);
        symtab_.exitScope();
    }
    --switchDepth_;
}

void SemanticAnalyzer::visit(ReturnStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    std::string file = fileForNode(node);

    if (node.value != nullptr) {
        node.value->accept(*this);
        node.resolvedType = node.value->resolvedType;
    } else {
        node.resolvedType = "void";
    }

    if (currentFunctionReturnType_.empty()) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "'return' statement outside of any function");
        return;
    }

    if (currentFunctionReturnType_ == "void") {
        if (node.value != nullptr) {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "void function '" + currentFunctionName_ + "' cannot return a value");
        }
        return;
    }

    // Non-void function
    if (node.value == nullptr) {
        errors_.reportSemanticError(
            file, node.line, node.column,
            "non-void function '" + currentFunctionName_ +
            "' must return a value of type '" + currentFunctionReturnType_ + "'");
        return;
    }

    if (!isAssignmentCompatible(currentFunctionReturnType_, node.resolvedType)) {
        errors_.reportSemanticError(
            file, node.line, node.column,
            "return type mismatch in function '" + currentFunctionName_ +
            "': expected '" + currentFunctionReturnType_ + "', got '" +
            node.resolvedType + "'");
    }
}

void SemanticAnalyzer::visit(BreakStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (loopDepth_ <= 0 && switchDepth_ <= 0) {
        errors_.reportSemanticError(
            fileForNode(node), node.line, node.column,
            "'break' statement is only valid inside a loop or switch statement");
    }
}

void SemanticAnalyzer::visit(ContinueStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (loopDepth_ <= 0) {
        errors_.reportSemanticError(
            fileForNode(node), node.line, node.column,
            "'continue' statement is only valid inside a loop");
    }
}

void SemanticAnalyzer::visit(IOStmtNode& node) {
    node.scopeId = symtab_.currentScopeId();
    std::string file = fileForNode(node);

    if (node.isPrint) {
        for (size_t i = 0; i < node.printArgs.size(); ++i) {
            node.printArgs[i]->accept(*this);
            const std::string& argType = node.printArgs[i]->resolvedType;
            if (!isErrorType(argType) && argType == "void") {
                errors_.reportSemanticError(
                    file, node.line, node.column,
                    "cannot pass 'void' expression as argument to 'print'");
            }
        }
    } else if (node.inputTarget != nullptr) {
        node.inputTarget->accept(*this);
        if (isErrorType(node.inputTarget->resolvedType)) return;

        SymbolEntry* baseSym = symtab_.lookup(node.inputTarget->baseName);
        bool isTargetConst = (baseSym != nullptr && baseSym->isConst) ||
                             (node.inputTarget->symbol != nullptr && node.inputTarget->symbol->isConst);
        if (isTargetConst) {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "cannot read into const variable '" + node.inputTarget->baseName +
                "' via 'input()'");
            return;
        }

        if (!isPrimitiveType(node.inputTarget->resolvedType)) {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "cannot read directly into non-primitive type '" +
                node.inputTarget->resolvedType + "' via 'input()'");
        }
    }
}

// ============================================================================
// Expression Type Checking, Multidimensional Arrays & Struct Member Access
// ============================================================================

void SemanticAnalyzer::visit(FuncCallNode& node) {
    node.scopeId = symtab_.currentScopeId();
    std::string file = fileForNode(node);

    for (size_t i = 0; i < node.args.size(); ++i) {
        node.args[i]->accept(*this);
    }

    SymbolEntry* sym = symtab_.lookup(node.calleeName);
    if (sym == nullptr) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "call to undeclared function '" + node.calleeName + "'");
        node.resolvedType = "error";
        return;
    }

    if (sym->category != SymbolCategory::Function) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "identifier '" + node.calleeName +
                                    "' is not a function and cannot be called");
        node.resolvedType = "error";
        return;
    }

    sym->isReferenced = true;
    node.symbol = sym;
    node.resolvedType = sym->returnType;

    if (node.args.size() != sym->paramTypes.size()) {
        errors_.reportSemanticError(
            file, node.line, node.column,
            "function '" + node.calleeName + "' expects " +
            std::to_string(sym->paramTypes.size()) + " argument(s), but " +
            std::to_string(node.args.size()) + " were provided");
        return;
    }

    for (size_t i = 0; i < node.args.size(); ++i) {
        const std::string& expectedType = sym->paramTypes[i];
        const std::string& actualType = node.args[i]->resolvedType;
        if (!isAssignmentCompatible(expectedType, actualType)) {
            errors_.reportSemanticError(
                file, node.args[i]->line, node.args[i]->column,
                "incompatible type for argument " + std::to_string(i + 1) +
                " of '" + node.calleeName + "': expected '" + expectedType +
                "', got '" + actualType + "'");
        }
    }
}

void SemanticAnalyzer::visit(LValueNode& node) {
    node.scopeId = symtab_.currentScopeId();
    std::string file = fileForNode(node);

    for (size_t i = 0; i < node.indices.size(); ++i) {
        node.indices[i]->accept(*this);
    }

    SymbolEntry* sym = symtab_.lookup(node.baseName);
    if (sym == nullptr) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "use of undeclared identifier '" + node.baseName + "'");
        node.resolvedType = "error";
        return;
    }

    if (sym->category == SymbolCategory::Function ||
        sym->category == SymbolCategory::StructType) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "'" + node.baseName + "' is not an assignable variable");
        node.resolvedType = "error";
        return;
    }

    sym->isReferenced = true;
    SymbolEntry* activeSym = sym;
    std::string currentType = sym->dataType;

    bool baseIsArray = (sym->category == SymbolCategory::Array || !sym->dimensions.empty());
    if (node.isArrayAccess()) {
        if (baseIsArray) {
            if (!validateArrayIndexing(sym, node.indices, node)) {
                node.resolvedType = "error";
                return;
            }
        } else if (!node.isMemberAccess()) {
            validateArrayIndexing(sym, node.indices, node);
            node.resolvedType = "error";
            return;
        }
    } else if (baseIsArray) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "cannot assign to bare array '" + node.baseName +
                                    "' without subscript indexing");
        node.resolvedType = "error";
        return;
    }

    if (node.isMemberAccess()) {
        for (size_t i = 0; i < node.memberChain.size(); ++i) {
            SymbolEntry* memSym = resolveStructMember(currentType, node.memberChain[i], node);
            if (memSym == nullptr) {
                node.resolvedType = "error";
                return;
            }
            activeSym = memSym;
            currentType = memSym->dataType;
        }

        bool memIsArray = !activeSym->dimensions.empty();
        if (memIsArray && !baseIsArray) {
            if (!node.isArrayAccess()) {
                errors_.reportSemanticError(file, node.line, node.column,
                                            "cannot assign to bare array member '" +
                                            activeSym->name + "' without subscript indexing");
                node.resolvedType = "error";
                return;
            }
            if (!validateArrayIndexing(activeSym, node.indices, node)) {
                node.resolvedType = "error";
                return;
            }
        } else if (!memIsArray && !baseIsArray && node.isArrayAccess()) {
            validateArrayIndexing(activeSym, node.indices, node);
            node.resolvedType = "error";
            return;
        }
    }

    node.symbol = activeSym;
    node.resolvedType = currentType;
}

void SemanticAnalyzer::visit(BinaryExprNode& node) {
    node.scopeId = symtab_.currentScopeId();
    std::string file = fileForNode(node);

    if (node.left != nullptr)  node.left->accept(*this);
    if (node.right != nullptr) node.right->accept(*this);

    if (node.left == nullptr || node.right == nullptr) {
        node.resolvedType = "error";
        return;
    }

    const std::string& lType = node.left->resolvedType;
    const std::string& rType = node.right->resolvedType;

    if (isErrorType(lType) || isErrorType(rType)) {
        node.resolvedType = "error";
        return;
    }

    node.isConstantExpr = (node.left->isConstantExpr && node.right->isConstantExpr);
    const std::string& op = node.op;

    if (op == "+" || op == "-" || op == "*" || op == "/") {
        if (!isNumericType(lType) || !isNumericType(rType)) {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "arithmetic operator '" + op + "' requires numeric operands, got '" +
                lType + "' and '" + rType + "'");
            node.resolvedType = "error";
            return;
        }
        node.resolvedType = promoteNumericTypes(lType, rType);
        return;
    }

    if (op == "%") {
        bool lhsInt = (lType == "int" || lType == "char");
        bool rhsInt = (rType == "int" || rType == "char");
        if (!lhsInt || !rhsInt) {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "modulo operator '%' requires 'int' operands, got '" +
                lType + "' and '" + rType + "'");
            node.resolvedType = "error";
            return;
        }
        node.resolvedType = "int";
        return;
    }

    if (op == "<" || op == ">" || op == "<=" || op == ">=") {
        if (!isNumericType(lType) || !isNumericType(rType)) {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "relational operator '" + op + "' requires numeric operands, got '" +
                lType + "' and '" + rType + "'");
            node.resolvedType = "error";
            return;
        }
        node.resolvedType = "bool";
        return;
    }

    if (op == "==" || op == "!=") {
        if (!isEqualityComparable(lType, rType)) {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "cannot compare incompatible types '" + lType + "' and '" +
                rType + "' with '" + op + "'");
            node.resolvedType = "error";
            return;
        }
        node.resolvedType = "bool";
        return;
    }

    if (op == "&&" || op == "and" || op == "||" || op == "or") {
        if (lType != "bool" || rType != "bool") {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "logical operator '" + op + "' requires 'bool' operands, got '" +
                lType + "' and '" + rType + "'");
            node.resolvedType = "error";
            return;
        }
        node.resolvedType = "bool";
        return;
    }

    node.resolvedType = "error";
}

void SemanticAnalyzer::visit(UnaryExprNode& node) {
    node.scopeId = symtab_.currentScopeId();
    std::string file = fileForNode(node);

    if (node.operand == nullptr) {
        node.resolvedType = "error";
        return;
    }

    node.operand->accept(*this);
    const std::string& opType = node.operand->resolvedType;
    if (isErrorType(opType)) {
        node.resolvedType = "error";
        return;
    }

    node.isConstantExpr = node.operand->isConstantExpr;

    if (node.op == "-") {
        if (!isNumericType(opType)) {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "unary '-' requires a numeric operand, got '" + opType + "'");
            node.resolvedType = "error";
            return;
        }
        node.resolvedType = (opType == "char") ? "int" : opType;
        return;
    }

    if (node.op == "!" || node.op == "not") {
        if (opType != "bool") {
            errors_.reportSemanticError(
                file, node.line, node.column,
                "logical negation '" + node.op + "' requires a 'bool' operand, got '" +
                opType + "'");
            node.resolvedType = "error";
            return;
        }
        node.resolvedType = "bool";
        return;
    }

    node.resolvedType = "error";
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
    std::string file = fileForNode(node);

    SymbolEntry* sym = symtab_.lookup(node.name);
    if (sym == nullptr) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "use of undeclared identifier '" + node.name + "'");
        node.resolvedType = "error";
        return;
    }

    if (sym->category == SymbolCategory::Function ||
        sym->category == SymbolCategory::StructType) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "'" + node.name + "' is not a value expression");
        node.resolvedType = "error";
        return;
    }

    if (sym->category == SymbolCategory::Array) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "cannot use bare array '" + node.name +
                                    "' as a scalar value without subscript indexing");
        node.resolvedType = "error";
        return;
    }

    sym->isReferenced = true;
    node.symbol = sym;
    node.resolvedType = sym->dataType;
}

void SemanticAnalyzer::visit(ArrayAccessExprNode& node) {
    node.scopeId = symtab_.currentScopeId();
    std::string file = fileForNode(node);

    for (size_t i = 0; i < node.indices.size(); ++i) {
        node.indices[i]->accept(*this);
    }

    SymbolEntry* sym = symtab_.lookup(node.arrayName);
    if (sym == nullptr) {
        errors_.reportSemanticError(file, node.line, node.column,
                                    "use of undeclared array '" + node.arrayName + "'");
        node.resolvedType = "error";
        return;
    }

    sym->isReferenced = true;
    if (!validateArrayIndexing(sym, node.indices, node)) {
        node.resolvedType = "error";
        return;
    }

    node.symbol = sym;
    node.resolvedType = sym->dataType;
}

void SemanticAnalyzer::visit(MemberAccessExprNode& node) {
    node.scopeId = symtab_.currentScopeId();
    if (node.object == nullptr) {
        node.resolvedType = "error";
        return;
    }

    node.object->accept(*this);
    const std::string& objType = node.object->resolvedType;
    if (isErrorType(objType)) {
        node.resolvedType = "error";
        return;
    }

    SymbolEntry* memSym = resolveStructMember(objType, node.memberName, node);
    if (memSym == nullptr) {
        node.resolvedType = "error";
        return;
    }

    node.symbol = memSym;
    node.resolvedType = memSym->dataType;
}

} // namespace citu

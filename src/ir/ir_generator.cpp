#include "../../include/ir/ir_generator.hpp"

namespace citu {

IRGenerator::IRGenerator(const SymbolTable* symtab, ErrorList& errors)
    : symtab_(symtab),
      errors_(errors),
      program_(),
      currentCFG_(nullptr),
      currentBlock_(nullptr),
      nextTempId_(0),
      lastExprResult_("") {}

std::string IRGenerator::newTemp() {
    return "t" + std::to_string(nextTempId_++);
}

std::string IRGenerator::evalExpr(ExprNode* expr) {
    lastExprResult_ = "";
    if (expr != nullptr) {
        expr->accept(*this);
    }
    return lastExprResult_;
}

void IRGenerator::generate(ProgramNode* program) {
    if (program != nullptr) {
        program->accept(*this);
    }
}

// ============================================================================
// Top-Level Program & Functions
// ============================================================================

void IRGenerator::visit(ProgramNode& node) {
    for (size_t i = 0; i < node.declarations.size(); ++i) {
        node.declarations[i]->accept(*this);
    }
}

void IRGenerator::visit(PreprocessorDirectiveNode&) {
    // Handled in Phase 2 Preprocessor
}

void IRGenerator::visit(StructDeclNode&) {
    // Struct layouts are stored in SymbolTable; no executable IR emitted
}

void IRGenerator::visit(ParamNode&) {
    // Parameter names are registered on the function CFG header
}

void IRGenerator::visit(FunctionDeclNode& node) {
    // Prototypes (e.g. from io.citu) have no body and emit no CFG
    if (node.isPrototype || node.body == nullptr) {
        return;
    }

    currentCFG_ = program_.createFunctionCFG(node.name, node.returnType);
    for (size_t i = 0; i < node.params.size(); ++i) {
        currentCFG_->addParamName(node.params[i]->name);
    }

    // Reset temporary counter per function for clean t0, t1, ... naming
    nextTempId_ = 0;
    currentBlock_ = currentCFG_->entryBlock();

    node.body->accept(*this);

    currentCFG_ = nullptr;
    currentBlock_ = nullptr;
}

void IRGenerator::visit(BlockNode& node) {
    for (size_t i = 0; i < node.statements.size(); ++i) {
        if (currentBlock_ != nullptr && currentBlock_->isTerminated()) {
            // Stop emitting unreachable instructions after GOTO/RETURN in the same block
            break;
        }
        node.statements[i]->accept(*this);
    }
}

// ============================================================================
// Sub-Phase 5.1: Linear Variable Declarations & Assignments
// ============================================================================

void IRGenerator::visit(VarDeclNode& node) {
    if (currentBlock_ == nullptr) return;
    if (node.initializer != nullptr) {
        std::string rhs = evalExpr(node.initializer);
        currentBlock_->emit("=", rhs, "", node.name);
    }
}

void IRGenerator::visit(ArrayDeclNode&) {
    // Stack space for arrays is reserved by the function frame layout (Phase 4/7)
}

void IRGenerator::visit(AssignStmtNode& node) {
    if (currentBlock_ == nullptr || node.target == nullptr) return;

    // Sub-Phase 5.1 handles simple scalar LValues; array/struct LValues are lowered in Sub-Phase 5.3
    std::string targetName = evalExpr(node.target);

    if (node.op == "++") {
        std::string tmp = newTemp();
        currentBlock_->emit("+", targetName, "1", tmp);
        currentBlock_->emit("=", tmp, "", targetName);
        return;
    }

    if (node.op == "--") {
        std::string tmp = newTemp();
        currentBlock_->emit("-", targetName, "1", tmp);
        currentBlock_->emit("=", tmp, "", targetName);
        return;
    }

    std::string rhs = evalExpr(node.value);

    if (node.op == "+=") {
        std::string tmp = newTemp();
        currentBlock_->emit("+", targetName, rhs, tmp);
        currentBlock_->emit("=", tmp, "", targetName);
        return;
    }

    if (node.op == "-=") {
        std::string tmp = newTemp();
        currentBlock_->emit("-", targetName, rhs, tmp);
        currentBlock_->emit("=", tmp, "", targetName);
        return;
    }

    // Direct assignment: target = rhs
    currentBlock_->emit("=", rhs, "", targetName);
}

// ============================================================================
// Sub-Phase 5.1: Linear Expressions (Math, Relational, Unary, Literals, Ids)
// ============================================================================

void IRGenerator::visit(BinaryExprNode& node) {
    if (currentBlock_ == nullptr) {
        lastExprResult_ = "";
        return;
    }

    // Bottom-up linear evaluation (short-circuiting for 'and'/'or' will be wired in Sub-Phase 5.2)
    std::string lhs = evalExpr(node.left);
    std::string rhs = evalExpr(node.right);
    std::string tmp = newTemp();

    std::string op = node.op;
    if (op == "and") op = "&&";
    if (op == "or")  op = "||";

    currentBlock_->emit(op, lhs, rhs, tmp);
    lastExprResult_ = tmp;
}

void IRGenerator::visit(UnaryExprNode& node) {
    if (currentBlock_ == nullptr) {
        lastExprResult_ = "";
        return;
    }

    std::string operand = evalExpr(node.operand);
    std::string tmp = newTemp();
    std::string irOp = (node.op == "-") ? "neg" : "not";

    currentBlock_->emit(irOp, operand, "", tmp);
    lastExprResult_ = tmp;
}

void IRGenerator::visit(LiteralNode& node) {
    lastExprResult_ = node.valueText;
}

void IRGenerator::visit(IdentifierExprNode& node) {
    lastExprResult_ = node.name;
}

void IRGenerator::visit(LValueNode& node) {
    // Simple scalar LValue in Sub-Phase 5.1 (array/struct LValue offset math added in Sub-Phase 5.3)
    lastExprResult_ = node.baseName;
}

// ============================================================================
// Placeholders for Sub-Phase 5.2 (Control Flow) & Sub-Phase 5.3 (Memory/Calls)
// ============================================================================

void IRGenerator::visit(IfStmtNode&) {}
void IRGenerator::visit(WhileStmtNode&) {}
void IRGenerator::visit(ForStmtNode&) {}
void IRGenerator::visit(CaseNode&) {}
void IRGenerator::visit(SwitchStmtNode&) {}
void IRGenerator::visit(ReturnStmtNode&) {}
void IRGenerator::visit(BreakStmtNode&) {}
void IRGenerator::visit(ContinueStmtNode&) {}
void IRGenerator::visit(IOStmtNode&) {}
void IRGenerator::visit(FuncCallNode&) { lastExprResult_ = ""; }
void IRGenerator::visit(ArrayAccessExprNode&) { lastExprResult_ = ""; }
void IRGenerator::visit(MemberAccessExprNode&) { lastExprResult_ = ""; }

} // namespace citu

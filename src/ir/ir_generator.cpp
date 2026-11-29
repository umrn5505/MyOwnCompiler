#include "../../include/ir/ir_generator.hpp"

namespace citu {

IRGenerator::IRGenerator(const SymbolTable* symtab, ErrorList& errors)
    : symtab_(symtab),
      errors_(errors),
      program_(),
      currentCFG_(nullptr),
      currentBlock_(nullptr),
      nextTempId_(0),
      lastExprResult_(""),
      breakTargets_(),
      continueTargets_() {}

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

void IRGenerator::visit(PreprocessorDirectiveNode&) {}

void IRGenerator::visit(StructDeclNode&) {}

void IRGenerator::visit(ParamNode&) {}

void IRGenerator::visit(FunctionDeclNode& node) {
    if (node.isPrototype || node.body == nullptr) {
        return;
    }

    currentCFG_ = program_.createFunctionCFG(node.name, node.returnType);
    for (size_t i = 0; i < node.params.size(); ++i) {
        currentCFG_->addParamName(node.params[i]->name);
    }

    nextTempId_ = 0;
    currentBlock_ = currentCFG_->entryBlock();
    breakTargets_.clear();
    continueTargets_.clear();

    node.body->accept(*this);

    currentCFG_ = nullptr;
    currentBlock_ = nullptr;
}

void IRGenerator::visit(BlockNode& node) {
    for (size_t i = 0; i < node.statements.size(); ++i) {
        if (currentBlock_ != nullptr && currentBlock_->isTerminated()) {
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

void IRGenerator::visit(ArrayDeclNode&) {}

void IRGenerator::visit(AssignStmtNode& node) {
    if (currentBlock_ == nullptr || node.target == nullptr) return;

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

    currentBlock_->emit("=", rhs, "", targetName);
}

// ============================================================================
// Sub-Phase 5.2: Dynamic CFG Wiring (if/else-if/else, while, for, switch, jumps)
// ============================================================================

void IRGenerator::visit(IfStmtNode& node) {
    if (currentCFG_ == nullptr || currentBlock_ == nullptr) return;

    BasicBlock* mergeBlock = currentCFG_->createBlock();

    // 1. Evaluate primary 'if' condition
    std::string condVal = evalExpr(node.condition);
    BasicBlock* thenBlock = currentCFG_->createBlock();
    bool hasFallback = (!node.elseIfBranches.empty() || node.elseBlock != nullptr);
    BasicBlock* nextBranchBlock = hasFallback ? currentCFG_->createBlock() : mergeBlock;

    currentBlock_->emit("IF_FALSE_GOTO", condVal, "", nextBranchBlock->label());
    currentCFG_->connect(currentBlock_, thenBlock);
    currentCFG_->connect(currentBlock_, nextBranchBlock);

    // Emit 'then' block
    currentBlock_ = thenBlock;
    if (node.thenBlock != nullptr) {
        node.thenBlock->accept(*this);
    }
    if (!currentBlock_->isTerminated()) {
        currentBlock_->emit("GOTO", "", "", mergeBlock->label());
        currentCFG_->connect(currentBlock_, mergeBlock);
    }

    // 2. Emit any 'else if' chain
    for (size_t i = 0; i < node.elseIfBranches.size(); ++i) {
        ElseIfBranch* branch = node.elseIfBranches[i];
        currentBlock_ = nextBranchBlock;

        std::string elifCond = evalExpr(branch->condition);
        BasicBlock* elifThenBlock = currentCFG_->createBlock();
        bool hasMoreFallback = (i + 1 < node.elseIfBranches.size() || node.elseBlock != nullptr);
        BasicBlock* nextFalse = hasMoreFallback ? currentCFG_->createBlock() : mergeBlock;

        currentBlock_->emit("IF_FALSE_GOTO", elifCond, "", nextFalse->label());
        currentCFG_->connect(currentBlock_, elifThenBlock);
        currentCFG_->connect(currentBlock_, nextFalse);

        currentBlock_ = elifThenBlock;
        if (branch->block != nullptr) {
            branch->block->accept(*this);
        }
        if (!currentBlock_->isTerminated()) {
            currentBlock_->emit("GOTO", "", "", mergeBlock->label());
            currentCFG_->connect(currentBlock_, mergeBlock);
        }

        nextBranchBlock = nextFalse;
    }

    // 3. Emit optional 'else' block
    if (node.elseBlock != nullptr) {
        currentBlock_ = nextBranchBlock;
        node.elseBlock->accept(*this);
        if (!currentBlock_->isTerminated()) {
            currentBlock_->emit("GOTO", "", "", mergeBlock->label());
            currentCFG_->connect(currentBlock_, mergeBlock);
        }
    }

    currentBlock_ = mergeBlock;
}

void IRGenerator::visit(WhileStmtNode& node) {
    if (currentCFG_ == nullptr || currentBlock_ == nullptr) return;

    BasicBlock* condBlock = currentCFG_->createBlock();
    BasicBlock* bodyBlock = currentCFG_->createBlock();
    BasicBlock* exitBlock = currentCFG_->createBlock();

    // Jump from current block into the loop condition header
    if (!currentBlock_->isTerminated()) {
        currentBlock_->emit("GOTO", "", "", condBlock->label());
        currentCFG_->connect(currentBlock_, condBlock);
    }

    // Condition block
    currentBlock_ = condBlock;
    std::string condVal = evalExpr(node.condition);
    currentBlock_->emit("IF_FALSE_GOTO", condVal, "", exitBlock->label());
    currentCFG_->connect(currentBlock_, bodyBlock);
    currentCFG_->connect(currentBlock_, exitBlock);

    // Loop body with break -> exitBlock, continue -> condBlock
    breakTargets_.push_back(exitBlock);
    continueTargets_.push_back(condBlock);

    currentBlock_ = bodyBlock;
    if (node.body != nullptr) {
        node.body->accept(*this);
    }
    if (!currentBlock_->isTerminated()) {
        currentBlock_->emit("GOTO", "", "", condBlock->label());
        currentCFG_->connect(currentBlock_, condBlock);
    }

    breakTargets_.pop_back();
    continueTargets_.pop_back();

    currentBlock_ = exitBlock;
}

void IRGenerator::visit(ForStmtNode& node) {
    if (currentCFG_ == nullptr || currentBlock_ == nullptr) return;

    // 1. Run initializer in the block preceding the loop
    if (node.initStmt != nullptr) {
        node.initStmt->accept(*this);
    }

    BasicBlock* condBlock   = currentCFG_->createBlock();
    BasicBlock* bodyBlock   = currentCFG_->createBlock();
    BasicBlock* updateBlock = currentCFG_->createBlock();
    BasicBlock* exitBlock   = currentCFG_->createBlock();

    if (!currentBlock_->isTerminated()) {
        currentBlock_->emit("GOTO", "", "", condBlock->label());
        currentCFG_->connect(currentBlock_, condBlock);
    }

    // 2. Condition header block
    currentBlock_ = condBlock;
    if (node.condition != nullptr) {
        std::string condVal = evalExpr(node.condition);
        currentBlock_->emit("IF_FALSE_GOTO", condVal, "", exitBlock->label());
        currentCFG_->connect(currentBlock_, bodyBlock);
        currentCFG_->connect(currentBlock_, exitBlock);
    } else {
        currentBlock_->emit("GOTO", "", "", bodyBlock->label());
        currentCFG_->connect(currentBlock_, bodyBlock);
    }

    // 3. Body block (break -> exitBlock, continue -> updateBlock)
    breakTargets_.push_back(exitBlock);
    continueTargets_.push_back(updateBlock);

    currentBlock_ = bodyBlock;
    if (node.body != nullptr) {
        node.body->accept(*this);
    }
    if (!currentBlock_->isTerminated()) {
        currentBlock_->emit("GOTO", "", "", updateBlock->label());
        currentCFG_->connect(currentBlock_, updateBlock);
    }

    breakTargets_.pop_back();
    continueTargets_.pop_back();

    // 4. Update block with back-edge to condBlock
    currentBlock_ = updateBlock;
    if (node.updateStmt != nullptr) {
        node.updateStmt->accept(*this);
    }
    if (!currentBlock_->isTerminated()) {
        currentBlock_->emit("GOTO", "", "", condBlock->label());
        currentCFG_->connect(currentBlock_, condBlock);
    }

    currentBlock_ = exitBlock;
}

void IRGenerator::visit(CaseNode& node) {
    if (node.body != nullptr) {
        node.body->accept(*this);
    }
}

void IRGenerator::visit(SwitchStmtNode& node) {
    if (currentCFG_ == nullptr || currentBlock_ == nullptr) return;

    std::string swVal = evalExpr(node.condition);
    BasicBlock* exitBlock = currentCFG_->createBlock();

    breakTargets_.push_back(exitBlock);

    for (size_t i = 0; i < node.cases.size(); ++i) {
        CaseNode* c = node.cases[i];
        std::string cmpTemp = newTemp();
        currentBlock_->emit("==", swVal, c->labelText, cmpTemp);

        BasicBlock* caseBodyBlock = currentCFG_->createBlock();
        bool hasMore = (i + 1 < node.cases.size() || node.defaultBlock != nullptr);
        BasicBlock* nextCheckBlock = hasMore ? currentCFG_->createBlock() : exitBlock;

        currentBlock_->emit("IF_FALSE_GOTO", cmpTemp, "", nextCheckBlock->label());
        currentCFG_->connect(currentBlock_, caseBodyBlock);
        currentCFG_->connect(currentBlock_, nextCheckBlock);

        currentBlock_ = caseBodyBlock;
        c->accept(*this);
        // Citu switch does not fall through: branch directly to exitBlock
        if (!currentBlock_->isTerminated()) {
            currentBlock_->emit("GOTO", "", "", exitBlock->label());
            currentCFG_->connect(currentBlock_, exitBlock);
        }

        currentBlock_ = nextCheckBlock;
    }

    if (node.defaultBlock != nullptr) {
        node.defaultBlock->accept(*this);
        if (!currentBlock_->isTerminated()) {
            currentBlock_->emit("GOTO", "", "", exitBlock->label());
            currentCFG_->connect(currentBlock_, exitBlock);
        }
    }

    breakTargets_.pop_back();
    currentBlock_ = exitBlock;
}

void IRGenerator::visit(BreakStmtNode&) {
    if (currentCFG_ == nullptr || currentBlock_ == nullptr || breakTargets_.empty()) return;
    if (currentBlock_->isTerminated()) return;

    BasicBlock* target = breakTargets_.back();
    currentBlock_->emit("GOTO", "", "", target->label());
    currentCFG_->connect(currentBlock_, target);
}

void IRGenerator::visit(ContinueStmtNode&) {
    if (currentCFG_ == nullptr || currentBlock_ == nullptr || continueTargets_.empty()) return;
    if (currentBlock_->isTerminated()) return;

    BasicBlock* target = continueTargets_.back();
    currentBlock_->emit("GOTO", "", "", target->label());
    currentCFG_->connect(currentBlock_, target);
}

// ============================================================================
// Short-Circuit Logical Evaluation ('and' / '&&' and 'or' / '||')
// ============================================================================

void IRGenerator::emitShortCircuitAnd(BinaryExprNode& node) {
    std::string resTemp = newTemp();
    std::string lhs = evalExpr(node.left);

    BasicBlock* rhsBlock   = currentCFG_->createBlock();
    BasicBlock* falseBlock = currentCFG_->createBlock();
    BasicBlock* endBlock   = currentCFG_->createBlock();

    currentBlock_->emit("IF_FALSE_GOTO", lhs, "", falseBlock->label());
    currentCFG_->connect(currentBlock_, rhsBlock);
    currentCFG_->connect(currentBlock_, falseBlock);

    // Only evaluate RHS when LHS is true
    currentBlock_ = rhsBlock;
    std::string rhs = evalExpr(node.right);
    currentBlock_->emit("=", rhs, "", resTemp);
    currentBlock_->emit("GOTO", "", "", endBlock->label());
    currentCFG_->connect(currentBlock_, endBlock);

    // Early-exit false block when LHS is false
    currentBlock_ = falseBlock;
    currentBlock_->emit("=", "false", "", resTemp);
    currentBlock_->emit("GOTO", "", "", endBlock->label());
    currentCFG_->connect(currentBlock_, endBlock);

    currentBlock_ = endBlock;
    lastExprResult_ = resTemp;
}

void IRGenerator::emitShortCircuitOr(BinaryExprNode& node) {
    std::string resTemp = newTemp();
    std::string lhs = evalExpr(node.left);

    BasicBlock* rhsBlock  = currentCFG_->createBlock();
    BasicBlock* trueBlock = currentCFG_->createBlock();
    BasicBlock* endBlock  = currentCFG_->createBlock();

    currentBlock_->emit("IF_TRUE_GOTO", lhs, "", trueBlock->label());
    currentCFG_->connect(currentBlock_, trueBlock);
    currentCFG_->connect(currentBlock_, rhsBlock);

    // Only evaluate RHS when LHS is false
    currentBlock_ = rhsBlock;
    std::string rhs = evalExpr(node.right);
    currentBlock_->emit("=", rhs, "", resTemp);
    currentBlock_->emit("GOTO", "", "", endBlock->label());
    currentCFG_->connect(currentBlock_, endBlock);

    // Early-exit true block when LHS is true
    currentBlock_ = trueBlock;
    currentBlock_->emit("=", "true", "", resTemp);
    currentBlock_->emit("GOTO", "", "", endBlock->label());
    currentCFG_->connect(currentBlock_, endBlock);

    currentBlock_ = endBlock;
    lastExprResult_ = resTemp;
}

// ============================================================================
// Expressions
// ============================================================================

void IRGenerator::visit(BinaryExprNode& node) {
    if (currentBlock_ == nullptr) {
        lastExprResult_ = "";
        return;
    }

    if (node.op == "&&" || node.op == "and") {
        emitShortCircuitAnd(node);
        return;
    }

    if (node.op == "||" || node.op == "or") {
        emitShortCircuitOr(node);
        return;
    }

    std::string lhs = evalExpr(node.left);
    std::string rhs = evalExpr(node.right);
    std::string tmp = newTemp();

    currentBlock_->emit(node.op, lhs, rhs, tmp);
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
    lastExprResult_ = node.baseName;
}

// ============================================================================
// Placeholders for Sub-Phase 5.3 (Memory Lowering, Function Calls & Returns)
// ============================================================================

void IRGenerator::visit(ReturnStmtNode&) {}
void IRGenerator::visit(IOStmtNode&) {}
void IRGenerator::visit(FuncCallNode&) { lastExprResult_ = ""; }
void IRGenerator::visit(ArrayAccessExprNode&) { lastExprResult_ = ""; }
void IRGenerator::visit(MemberAccessExprNode&) { lastExprResult_ = ""; }

} // namespace citu

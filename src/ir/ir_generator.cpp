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
// Sub-Phase 5.3 Memory Lowering & Runtime Library Helpers
// ============================================================================

// Lowers N-D array indexing into flat row-major byte offset TAC:
// offset(i0, i1, ..., i_{n-1}) = ((...((i0 * d1 + i1) * d2 + i2)...) * sizeof(T))
std::string IRGenerator::emitArrayByteOffset(const SymbolEntry* arraySym,
                                             const NodeList<ExprNode*>& indices) {
    if (indices.empty()) {
        return "0";
    }

    std::string acc = evalExpr(indices[0]);

    if (arraySym != nullptr) {
        for (size_t k = 1; k < indices.size(); ++k) {
            int dimSize = (k < arraySym->dimensions.size()) ? arraySym->dimensions[k] : 1;
            std::string mulTmp = newTemp();
            currentBlock_->emit("*", acc, std::to_string(dimSize), mulTmp);

            std::string idxVal = evalExpr(indices[k]);
            std::string addTmp = newTemp();
            currentBlock_->emit("+", mulTmp, idxVal, addTmp);
            acc = addTmp;
        }
    }

    int elemSize = 4;
    if (arraySym != nullptr && symtab_ != nullptr) {
        elemSize = symtab_->typeSizeInBytes(arraySym->dataType);
    }

    std::string byteTmp = newTemp();
    currentBlock_->emit("*", acc, std::to_string(elemSize), byteTmp);
    return byteTmp;
}

int IRGenerator::resolveStructChainByteOffset(const std::string& baseStructType,
                                              const NodeList<std::string>& memberChain) const {
    if (symtab_ == nullptr || symtab_->globalScope() == nullptr) {
        return 0;
    }

    int totalOffset = 0;
    std::string currType = baseStructType;

    for (size_t i = 0; i < memberChain.size(); ++i) {
        const SymbolEntry* stSym = symtab_->globalScope()->lookupLocal(currType);
        if (stSym == nullptr || stSym->memberScope == nullptr) {
            break;
        }
        const SymbolEntry* memSym = stSym->memberScope->lookupLocal(memberChain[i]);
        if (memSym == nullptr) {
            break;
        }
        if (memSym->memoryOffset >= 0) {
            totalOffset += memSym->memoryOffset;
        }
        currType = memSym->dataType;
    }

    return totalOffset;
}

bool IRGenerator::resolveMemberAccessChain(const MemberAccessExprNode* node,
                                           std::string& outBaseName,
                                           int& outTotalOffset) const {
    if (node == nullptr) return false;

    int fieldOffset = (node->symbol != nullptr && node->symbol->memoryOffset >= 0)
                          ? node->symbol->memoryOffset
                          : 0;

    if (const auto* idObj = dynamic_cast<const IdentifierExprNode*>(node->object)) {
        outBaseName = idObj->name;
        outTotalOffset = fieldOffset;
        return true;
    }

    if (const auto* nested = dynamic_cast<const MemberAccessExprNode*>(node->object)) {
        int innerOffset = 0;
        if (resolveMemberAccessChain(nested, outBaseName, innerOffset)) {
            outTotalOffset = innerOffset + fieldOffset;
            return true;
        }
    }

    return false;
}

std::string IRGenerator::emitLoadFromLValue(LValueNode* target,
                                            std::string& outBaseName,
                                            std::string& outByteOffset,
                                            bool& outIsIndexed) {
    outBaseName = target->baseName;
    outByteOffset = "";
    outIsIndexed = false;

    if (target->isArrayAccess() && !target->isMemberAccess()) {
        outIsIndexed = true;
        outByteOffset = emitArrayByteOffset(target->symbol, target->indices);
        std::string tmp = newTemp();
        currentBlock_->emit("=[]", outBaseName, outByteOffset, tmp);
        return tmp;
    }

    if (target->isMemberAccess()) {
        outIsIndexed = true;
        // Find the base struct variable's type from SymbolTable scopes
        std::string baseType = "";
        if (symtab_ != nullptr) {
            const NodeList<ScopeTable*>& scopes = symtab_->allScopes();
            for (size_t s = 0; s < scopes.size(); ++s) {
                if (scopes[s]->scopeId() == target->scopeId) {
                    const SymbolEntry* baseSym = scopes[s]->lookupChain(target->baseName);
                    if (baseSym != nullptr) baseType = baseSym->dataType;
                    break;
                }
            }
        }
        int memOff = resolveStructChainByteOffset(baseType, target->memberChain);
        outByteOffset = std::to_string(memOff);
        std::string tmp = newTemp();
        currentBlock_->emit("=[]", outBaseName, outByteOffset, tmp);
        return tmp;
    }

    return outBaseName;
}

void IRGenerator::emitStoreToLValue(LValueNode* target, const std::string& rhsVal) {
    if (target == nullptr || currentBlock_ == nullptr) return;

    if (target->isArrayAccess() && !target->isMemberAccess()) {
        std::string byteOffset = emitArrayByteOffset(target->symbol, target->indices);
        currentBlock_->emit("[]=", byteOffset, rhsVal, target->baseName);
        return;
    }

    if (target->isMemberAccess()) {
        std::string baseType = "";
        if (symtab_ != nullptr) {
            const NodeList<ScopeTable*>& scopes = symtab_->allScopes();
            for (size_t s = 0; s < scopes.size(); ++s) {
                if (scopes[s]->scopeId() == target->scopeId) {
                    const SymbolEntry* baseSym = scopes[s]->lookupChain(target->baseName);
                    if (baseSym != nullptr) baseType = baseSym->dataType;
                    break;
                }
            }
        }
        int memOff = resolveStructChainByteOffset(baseType, target->memberChain);
        currentBlock_->emit("[]=", std::to_string(memOff), rhsVal, target->baseName);
        return;
    }

    currentBlock_->emit("=", rhsVal, "", target->baseName);
}

std::string IRGenerator::printRuntimeForType(const std::string& typeName) {
    if (typeName == "float")  return "__citu_print_float";
    if (typeName == "char")   return "__citu_print_char";
    if (typeName == "bool")   return "__citu_print_bool";
    if (typeName == "string") return "__citu_print_string";
    return "__citu_print_int";
}

std::string IRGenerator::inputRuntimeForType(const std::string& typeName) {
    if (typeName == "float")  return "__citu_input_float";
    if (typeName == "char")   return "__citu_input_char";
    if (typeName == "bool")   return "__citu_input_bool";
    if (typeName == "string") return "__citu_input_string";
    return "__citu_input_int";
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

    // For void functions whose final block falls off the end, wire cleanly to exitBlock
    if (currentBlock_ != nullptr && !currentBlock_->isTerminated()) {
        if (node.returnType == "void") {
            currentBlock_->emit("RETURN", "", "", "");
            BasicBlock* exitBlk = currentCFG_->ensureExitBlock();
            if (currentBlock_ != exitBlk) {
                currentCFG_->connect(currentBlock_, exitBlk);
            }
        }
    }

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
// Variable Declarations & Assignments (Scalar, Array & Struct LValues)
// ============================================================================

void IRGenerator::visit(VarDeclNode& node) {
    if (currentBlock_ == nullptr) return;
    if (node.isStatic && currentCFG_ != nullptr) {
        std::string initVal = "0";
        if (node.initializer != nullptr) {
            if (const LiteralNode* lit = dynamic_cast<const LiteralNode*>(node.initializer)) {
                initVal = lit->valueText;
            } else if (const UnaryExprNode* un = dynamic_cast<const UnaryExprNode*>(node.initializer)) {
                if (un->op == "-") {
                    if (const LiteralNode* lit = dynamic_cast<const LiteralNode*>(un->operand)) {
                        initVal = "-" + lit->valueText;
                    }
                }
            }
        }
        // Static locals are initialized once in Mach-O __DATA,__data at load time,
        // NOT reset on every invocation of the enclosing function.
        currentCFG_->addPersistentVar(node.name, initVal);
        return;
    }
    if (node.initializer != nullptr) {
        std::string rhs = evalExpr(node.initializer);
        currentBlock_->emit("=", rhs, "", node.name);
    }
}

void IRGenerator::visit(ArrayDeclNode&) {}

void IRGenerator::visit(AssignStmtNode& node) {
    if (currentBlock_ == nullptr || node.target == nullptr) return;

    // Direct assignment (=): evaluate RHS and store directly into scalar / array / struct slot
    if (node.op == "=") {
        std::string rhs = evalExpr(node.value);
        emitStoreToLValue(node.target, rhs);
        return;
    }

    // Compound assignment (+=, -=) or inc/dec (++, --):
    // Compute address/offset once, load old value, compute new value, store back
    std::string baseName;
    std::string byteOffset;
    bool isIndexed = false;
    std::string oldVal = emitLoadFromLValue(node.target, baseName, byteOffset, isIndexed);

    std::string arithOp = (node.op == "++" || node.op == "+=") ? "+" : "-";
    std::string rhsVal  = (node.op == "++" || node.op == "--") ? "1" : evalExpr(node.value);

    std::string resTmp = newTemp();
    currentBlock_->emit(arithOp, oldVal, rhsVal, resTmp);

    if (isIndexed) {
        currentBlock_->emit("[]=", byteOffset, resTmp, baseName);
    } else {
        currentBlock_->emit("=", resTmp, "", baseName);
    }
}

// ============================================================================
// Control Flow Graph Wiring (if/else-if/else, while, for, switch, jumps)
// ============================================================================

void IRGenerator::visit(IfStmtNode& node) {
    if (currentCFG_ == nullptr || currentBlock_ == nullptr) return;

    BasicBlock* mergeBlock = currentCFG_->createBlock();

    std::string condVal = evalExpr(node.condition);
    BasicBlock* thenBlock = currentCFG_->createBlock();
    bool hasFallback = (!node.elseIfBranches.empty() || node.elseBlock != nullptr);
    BasicBlock* nextBranchBlock = hasFallback ? currentCFG_->createBlock() : mergeBlock;

    currentBlock_->emit("IF_FALSE_GOTO", condVal, "", nextBranchBlock->label());
    currentCFG_->connect(currentBlock_, thenBlock);
    currentCFG_->connect(currentBlock_, nextBranchBlock);

    currentBlock_ = thenBlock;
    if (node.thenBlock != nullptr) {
        node.thenBlock->accept(*this);
    }
    if (!currentBlock_->isTerminated()) {
        currentBlock_->emit("GOTO", "", "", mergeBlock->label());
        currentCFG_->connect(currentBlock_, mergeBlock);
    }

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

    if (!currentBlock_->isTerminated()) {
        currentBlock_->emit("GOTO", "", "", condBlock->label());
        currentCFG_->connect(currentBlock_, condBlock);
    }

    currentBlock_ = condBlock;
    std::string condVal = evalExpr(node.condition);
    currentBlock_->emit("IF_FALSE_GOTO", condVal, "", exitBlock->label());
    currentCFG_->connect(currentBlock_, bodyBlock);
    currentCFG_->connect(currentBlock_, exitBlock);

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

void IRGenerator::visit(ReturnStmtNode& node) {
    if (currentCFG_ == nullptr || currentBlock_ == nullptr) return;

    std::string retVal = "";
    if (node.value != nullptr) {
        retVal = evalExpr(node.value);
    }

    currentBlock_->emit("RETURN", retVal, "", "");
    BasicBlock* exitBlk = currentCFG_->ensureExitBlock();
    if (currentBlock_ != exitBlk) {
        currentCFG_->connect(currentBlock_, exitBlk);
    }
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

void IRGenerator::visit(IOStmtNode& node) {
    if (currentBlock_ == nullptr) return;

    if (node.isPrint) {
        for (size_t i = 0; i < node.printArgs.size(); ++i) {
            ExprNode* arg = node.printArgs[i];
            std::string val = evalExpr(arg);
            std::string rtFunc = printRuntimeForType(arg->resolvedType);
            currentBlock_->emit("PARAM", val, "", "");
            currentBlock_->emit("CALL", rtFunc, "1", "");
        }
        currentBlock_->emit("CALL", "__citu_print_endl", "0", "");
    } else if (node.inputTarget != nullptr) {
        std::string rtFunc = inputRuntimeForType(node.inputTarget->resolvedType);
        std::string tmp = newTemp();
        currentBlock_->emit("CALL", rtFunc, "0", tmp);
        emitStoreToLValue(node.inputTarget, tmp);
    }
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

    currentBlock_ = rhsBlock;
    std::string rhs = evalExpr(node.right);
    currentBlock_->emit("=", rhs, "", resTemp);
    currentBlock_->emit("GOTO", "", "", endBlock->label());
    currentCFG_->connect(currentBlock_, endBlock);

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

    currentBlock_ = rhsBlock;
    std::string rhs = evalExpr(node.right);
    currentBlock_->emit("=", rhs, "", resTemp);
    currentBlock_->emit("GOTO", "", "", endBlock->label());
    currentCFG_->connect(currentBlock_, endBlock);

    currentBlock_ = trueBlock;
    currentBlock_->emit("=", "true", "", resTemp);
    currentBlock_->emit("GOTO", "", "", endBlock->label());
    currentCFG_->connect(currentBlock_, endBlock);

    currentBlock_ = endBlock;
    lastExprResult_ = resTemp;
}

// ============================================================================
// Expressions, Calls, Multidimensional Array Access & Struct Member Access
// ============================================================================

void IRGenerator::visit(FuncCallNode& node) {
    if (currentBlock_ == nullptr) {
        lastExprResult_ = "";
        return;
    }

    // Evaluate all argument expressions before emitting PARAM quadruples
    NodeList<std::string> argVals;
    for (size_t i = 0; i < node.args.size(); ++i) {
        argVals.push_back(evalExpr(node.args[i]));
    }

    for (size_t i = 0; i < argVals.size(); ++i) {
        currentBlock_->emit("PARAM", argVals[i], "", "");
    }

    std::string argCountStr = std::to_string(argVals.size());
    if (node.resolvedType == "void" || node.resolvedType.empty()) {
        currentBlock_->emit("CALL", node.calleeName, argCountStr, "");
        lastExprResult_ = "";
    } else {
        std::string resTmp = newTemp();
        currentBlock_->emit("CALL", node.calleeName, argCountStr, resTmp);
        lastExprResult_ = resTmp;
    }
}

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

void IRGenerator::visit(ArrayAccessExprNode& node) {
    if (currentBlock_ == nullptr) {
        lastExprResult_ = "";
        return;
    }

    std::string byteOffset = emitArrayByteOffset(node.symbol, node.indices);
    std::string resTmp = newTemp();
    currentBlock_->emit("=[]", node.arrayName, byteOffset, resTmp);
    lastExprResult_ = resTmp;
}

void IRGenerator::visit(MemberAccessExprNode& node) {
    if (currentBlock_ == nullptr) {
        lastExprResult_ = "";
        return;
    }

    std::string baseName;
    int totalOffset = 0;
    if (resolveMemberAccessChain(&node, baseName, totalOffset)) {
        std::string resTmp = newTemp();
        currentBlock_->emit("=[]", baseName, std::to_string(totalOffset), resTmp);
        lastExprResult_ = resTmp;
        return;
    }

    // Fallback for expression-based struct object
    std::string objVal = evalExpr(node.object);
    int fieldOff = (node.symbol != nullptr && node.symbol->memoryOffset >= 0)
                       ? node.symbol->memoryOffset
                       : 0;
    std::string resTmp = newTemp();
    currentBlock_->emit("=[]", objVal, std::to_string(fieldOff), resTmp);
    lastExprResult_ = resTmp;
}

} // namespace citu

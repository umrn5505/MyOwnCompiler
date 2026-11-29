#ifndef CITU_CFG_HPP
#define CITU_CFG_HPP

#include "../common/node_list.hpp"
#include "basic_block.hpp"
#include <string>

namespace citu {

// ============================================================================
// CFG — Control Flow Graph for a Single Function
// Owns all BasicBlock* instances created for this function and cleans them up
// cleanly via RAII (~CFG -> deleteAllNodes).
// ============================================================================
class CFG {
private:
    std::string           functionName_;
    std::string           returnType_;
    NodeList<std::string> paramNames_;
    NodeList<BasicBlock*> blocks_;
    BasicBlock*           entryBlock_;
    BasicBlock*           exitBlock_;
    int                   nextBlockId_;

public:
    CFG(const std::string& funcName, const std::string& retType = "int")
        : functionName_(funcName),
          returnType_(retType),
          paramNames_(),
          blocks_(),
          entryBlock_(nullptr),
          exitBlock_(nullptr),
          nextBlockId_(0) {
        entryBlock_ = createBlock();
    }

    ~CFG() {
        deleteAllNodes(blocks_);
        entryBlock_ = nullptr;
        exitBlock_ = nullptr;
    }

    CFG(const CFG&) = delete;
    CFG& operator=(const CFG&) = delete;

    // Allocate and register a new BasicBlock (B0, B1, B2, ...)
    BasicBlock* createBlock() {
        BasicBlock* blk = new BasicBlock(nextBlockId_++);
        blocks_.push_back(blk);
        return blk;
    }

    void connect(BasicBlock* from, BasicBlock* to) {
        if (from != nullptr && to != nullptr) {
            from->addSuccessor(to);
        }
    }

    void addParamName(const std::string& param) {
        paramNames_.push_back(param);
    }

    void setExitBlock(BasicBlock* exitBlk) { exitBlock_ = exitBlk; }

    const std::string& functionName() const { return functionName_; }
    const std::string& returnType() const { return returnType_; }
    const NodeList<std::string>& paramNames() const { return paramNames_; }
    BasicBlock* entryBlock() const { return entryBlock_; }
    BasicBlock* exitBlock() const { return exitBlock_; }
    const NodeList<BasicBlock*>& blocks() const { return blocks_; }
    size_t blockCount() const { return blocks_.size(); }
};

// ============================================================================
// IRProgram — Top-Level IR Container Owning One CFG per Defined Function
// ============================================================================
class IRProgram {
private:
    NodeList<CFG*> functions_;

public:
    IRProgram() : functions_() {}

    ~IRProgram() {
        deleteAllNodes(functions_);
    }

    IRProgram(const IRProgram&) = delete;
    IRProgram& operator=(const IRProgram&) = delete;

    CFG* createFunctionCFG(const std::string& funcName, const std::string& retType) {
        CFG* cfg = new CFG(funcName, retType);
        functions_.push_back(cfg);
        return cfg;
    }

    CFG* findFunction(const std::string& funcName) const {
        for (size_t i = 0; i < functions_.size(); ++i) {
            if (functions_[i]->functionName() == funcName) {
                return functions_[i];
            }
        }
        return nullptr;
    }

    const NodeList<CFG*>& functions() const { return functions_; }
    size_t functionCount() const { return functions_.size(); }
};

} // namespace citu

#endif // CITU_CFG_HPP

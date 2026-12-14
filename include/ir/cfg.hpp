#ifndef CITU_CFG_HPP
#define CITU_CFG_HPP

#include "../common/error_reporter.hpp"
#include "../common/node_list.hpp"
#include "basic_block.hpp"
#include <fstream>
#include <sstream>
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
    NodeList<std::string> persistentVars_;     // static locals whose values must survive exit
    NodeList<std::string> persistentInitVals_; // static load-time initializers (parallel to persistentVars_)
    NodeList<BasicBlock*> blocks_;
    BasicBlock*           entryBlock_;
    BasicBlock*           exitBlock_;
    int                   nextBlockId_;

    static std::string formatBlockList(const NodeList<BasicBlock*>& list) {
        std::ostringstream oss;
        oss << "[";
        for (size_t i = 0; i < list.size(); ++i) {
            if (i > 0) oss << ", ";
            oss << list[i]->label();
        }
        oss << "]";
        return oss.str();
    }

public:
    CFG(const std::string& funcName, const std::string& retType = "int")
        : functionName_(funcName),
          returnType_(retType),
          paramNames_(),
          persistentVars_(),
          persistentInitVals_(),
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

    void disconnect(BasicBlock* from, BasicBlock* to) {
        if (from != nullptr && to != nullptr) {
            from->removeSuccessor(to);
        }
    }

    BasicBlock* findBlockByLabel(const std::string& label) const {
        for (size_t i = 0; i < blocks_.size(); ++i) {
            if (blocks_[i]->label() == label) {
                return blocks_[i];
            }
        }
        return nullptr;
    }

    // Create a dedicated loop PREHEADER block, redirect all outside predecessors
    // of 'header' to jump into the pre-header, and wire preHeader -> header.
    BasicBlock* insertPreHeader(BasicBlock* header,
                                const NodeList<BasicBlock*>& outsidePreds) {
        if (header == nullptr || outsidePreds.empty()) return nullptr;

        BasicBlock* preHeader = createBlock();
        preHeader->setPreHeader(true);

        for (size_t i = 0; i < outsidePreds.size(); ++i) {
            BasicBlock* pred = outsidePreds[i];
            if (pred == nullptr) continue;

            disconnect(pred, header);
            connect(pred, preHeader);

            // Rewrite any jump targeting header->label() to target preHeader->label()
            NodeList<Quadruple>& pInsns = pred->instructions();
            if (!pInsns.empty()) {
                Quadruple& last = pInsns[pInsns.size() - 1];
                if ((last.op == "GOTO" || last.op == "IF_FALSE_GOTO" ||
                     last.op == "IF_TRUE_GOTO") &&
                    last.result == header->label()) {
                    last.result = preHeader->label();
                }
            }
        }

        preHeader->emit("GOTO", "", "", header->label());
        connect(preHeader, header);
        return preHeader;
    }

    // Prune all BasicBlocks unreachable from entryBlock_ via BFS over successors_
    // Returns the number of pruned blocks.
    int pruneUnreachableBlocks() {
        if (entryBlock_ == nullptr) return 0;

        NodeList<BasicBlock*> reachable;
        auto isReachable = [&](const BasicBlock* blk) -> bool {
            for (size_t i = 0; i < reachable.size(); ++i) {
                if (reachable[i] == blk) return true;
            }
            return false;
        };

        reachable.push_back(entryBlock_);
        size_t head = 0;
        while (head < reachable.size()) {
            BasicBlock* curr = reachable[head++];
            const NodeList<BasicBlock*>& succs = curr->successors();
            for (size_t i = 0; i < succs.size(); ++i) {
                if (succs[i] != nullptr && !isReachable(succs[i])) {
                    reachable.push_back(succs[i]);
                }
            }
        }

        if (reachable.size() == blocks_.size()) {
            return 0;
        }

        NodeList<BasicBlock*> kept;
        int pruned = 0;
        for (size_t i = 0; i < blocks_.size(); ++i) {
            BasicBlock* blk = blocks_[i];
            if (isReachable(blk)) {
                kept.push_back(blk);
            } else {
                blk->clearEdges();
                if (blk == exitBlock_) {
                    exitBlock_ = nullptr;
                }
                delete blk;
                ++pruned;
            }
        }

        blocks_.clear();
        for (size_t i = 0; i < kept.size(); ++i) {
            blocks_.push_back(kept[i]);
        }
        return pruned;
    }

    void addParamName(const std::string& param) {
        paramNames_.push_back(param);
    }

    void addPersistentVar(const std::string& varName, const std::string& initVal = "0") {
        for (size_t i = 0; i < persistentVars_.size(); ++i) {
            if (persistentVars_[i] == varName) {
                persistentInitVals_[i] = initVal;
                return;
            }
        }
        persistentVars_.push_back(varName);
        persistentInitVals_.push_back(initVal);
    }

    const NodeList<std::string>& persistentVars() const { return persistentVars_; }

    std::string getPersistentInitVal(const std::string& varName) const {
        for (size_t i = 0; i < persistentVars_.size(); ++i) {
            if (persistentVars_[i] == varName) {
                return persistentInitVals_[i];
            }
        }
        return "0";
    }

    void setExitBlock(BasicBlock* exitBlk) { exitBlock_ = exitBlk; }

    BasicBlock* ensureExitBlock() {
        if (exitBlock_ == nullptr) {
            exitBlock_ = createBlock();
        }
        return exitBlock_;
    }

    const std::string& functionName() const { return functionName_; }
    const std::string& returnType() const { return returnType_; }
    const NodeList<std::string>& paramNames() const { return paramNames_; }
    BasicBlock* entryBlock() const { return entryBlock_; }
    BasicBlock* exitBlock() const { return exitBlock_; }
    const NodeList<BasicBlock*>& blocks() const { return blocks_; }
    size_t blockCount() const { return blocks_.size(); }

    // Serialize this function's CFG showing block headers, Preds/Succs, and linear TAC
    std::string format() const {
        std::ostringstream out;
        out << "FUNCTION " << functionName_ << "(";
        for (size_t i = 0; i < paramNames_.size(); ++i) {
            if (i > 0) out << ", ";
            out << paramNames_[i];
        }
        out << ") -> " << returnType_ << ":\n";

        for (size_t i = 0; i < blocks_.size(); ++i) {
            const BasicBlock* blk = blocks_[i];
            out << "  BLOCK " << blk->label();
            if (blk == entryBlock_) out << " (ENTRY)";
            if (blk->isPreHeader()) out << " (PREHEADER)";
            if (blk == exitBlock_)  out << " (EXIT)";
            out << ":\n";
            out << "    Preds: " << formatBlockList(blk->predecessors())
                << " | Succs: " << formatBlockList(blk->successors()) << "\n";

            const NodeList<Quadruple>& instrs = blk->instructions();
            if (instrs.empty()) {
                out << "    (empty)\n";
            } else {
                for (size_t q = 0; q < instrs.size(); ++q) {
                    out << "    " << instrs[q].toTACString() << "\n";
                }
            }
        }
        return out.str();
    }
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
    NodeList<CFG*>& functions() { return functions_; }
    size_t functionCount() const { return functions_.size(); }

    std::string formatIR(const std::string& sourceFileName = "") const {
        std::ostringstream out;
        out << "# Citu Intermediate Representation (Direct CFG + Three-Address Code)\n";
        if (!sourceFileName.empty()) {
            out << "# source: " << sourceFileName << "\n";
        }
        out << "# functions: " << functions_.size() << "\n\n";
        for (size_t i = 0; i < functions_.size(); ++i) {
            out << functions_[i]->format();
            if (i + 1 < functions_.size()) {
                out << "\n";
            }
        }
        return out.str();
    }

    std::string formatOptIR(const std::string& sourceFileName = "",
                            const std::string& optSummary = "") const {
        std::ostringstream out;
        out << "# Citu Optimized Intermediate Representation (Machine-Independent CFG + TAC)\n";
        if (!sourceFileName.empty()) {
            out << "# source: " << sourceFileName << "\n";
        }
        out << "# functions: " << functions_.size() << "\n";
        if (!optSummary.empty()) {
            out << "# optimizations: " << optSummary << "\n";
        }
        out << "\n";
        for (size_t i = 0; i < functions_.size(); ++i) {
            out << functions_[i]->format();
            if (i + 1 < functions_.size()) {
                out << "\n";
            }
        }
        return out.str();
    }

    bool writeIRFile(const std::string& sourceFileName,
                     const std::string& outputPath,
                     ErrorList& errors) const {
        std::ofstream out(outputPath);
        if (!out.is_open()) {
            errors.reportError(ErrorPhase::Semantic, outputPath, 1, 1,
                               "unable to write IR file '" + outputPath + "'");
            return false;
        }
        out << formatIR(sourceFileName);
        return true;
    }

    bool writeOptIRFile(const std::string& sourceFileName,
                        const std::string& outputPath,
                        const std::string& optSummary,
                        ErrorList& errors) const {
        std::ofstream out(outputPath);
        if (!out.is_open()) {
            errors.reportError(ErrorPhase::Semantic, outputPath, 1, 1,
                               "unable to write optimized IR file '" + outputPath + "'");
            return false;
        }
        out << formatOptIR(sourceFileName, optSummary);
        return true;
    }
};

} // namespace citu

#endif // CITU_CFG_HPP

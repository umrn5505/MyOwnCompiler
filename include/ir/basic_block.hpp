#ifndef CITU_BASIC_BLOCK_HPP
#define CITU_BASIC_BLOCK_HPP

#include "../common/node_list.hpp"
#include "tac.hpp"
#include <string>

namespace citu {

// ============================================================================
// BasicBlock — Single Straight-Line Node in a Control Flow Graph (CFG)
// Uses custom NodeList<T> containers for instructions and predecessor/successor
// edges, with bidirectional edge wiring and duplicate-edge protection.
// ============================================================================
class BasicBlock {
private:
    int                   id_;
    std::string           label_;
    bool                  isPreHeader_;
    NodeList<Quadruple>   instructions_;
    NodeList<BasicBlock*> predecessors_;
    NodeList<BasicBlock*> successors_;

    static bool containsBlock(const NodeList<BasicBlock*>& list, const BasicBlock* target) {
        for (size_t i = 0; i < list.size(); ++i) {
            if (list[i] == target) return true;
        }
        return false;
    }

    static void removeBlockFromList(NodeList<BasicBlock*>& list, const BasicBlock* target) {
        NodeList<BasicBlock*> kept;
        for (size_t i = 0; i < list.size(); ++i) {
            if (list[i] != target) {
                kept.push_back(list[i]);
            }
        }
        list.clear();
        for (size_t i = 0; i < kept.size(); ++i) {
            list.push_back(kept[i]);
        }
    }

public:
    explicit BasicBlock(int id)
        : id_(id),
          label_("B" + std::to_string(id)),
          isPreHeader_(false),
          instructions_(),
          predecessors_(),
          successors_() {}

    ~BasicBlock() = default;

    BasicBlock(const BasicBlock&) = delete;
    BasicBlock& operator=(const BasicBlock&) = delete;

    void emit(const Quadruple& quad) {
        instructions_.push_back(quad);
    }

    void emit(const std::string& op,
              const std::string& arg1,
              const std::string& arg2,
              const std::string& result) {
        instructions_.push_back(Quadruple(op, arg1, arg2, result));
    }

    // Wire a directed CFG edge: this -> target (and target.predecessors += this)
    void addSuccessor(BasicBlock* target) {
        if (target == nullptr) return;
        if (!containsBlock(successors_, target)) {
            successors_.push_back(target);
        }
        if (!containsBlock(target->predecessors_, this)) {
            target->predecessors_.push_back(this);
        }
    }

    // Remove directed CFG edge: this -> target (and target.predecessors -= this)
    void removeSuccessor(BasicBlock* target) {
        if (target == nullptr) return;
        removeBlockFromList(successors_, target);
        removeBlockFromList(target->predecessors_, this);
    }

    // Disconnect all incoming and outgoing CFG edges cleanly before pruning
    void clearEdges() {
        while (!successors_.empty()) {
            removeSuccessor(successors_[0]);
        }
        while (!predecessors_.empty()) {
            predecessors_[0]->removeSuccessor(this);
        }
    }

    // Returns true if this block already ends with an unconditional terminator
    bool isTerminated() const {
        if (instructions_.empty()) return false;
        const std::string& lastOp = instructions_.back().op;
        return lastOp == "GOTO" || lastOp == "RETURN";
    }

    int id() const { return id_; }
    const std::string& label() const { return label_; }
    bool isPreHeader() const { return isPreHeader_; }
    void setPreHeader(bool flag) { isPreHeader_ = flag; }
    const NodeList<Quadruple>& instructions() const { return instructions_; }
    NodeList<Quadruple>& instructions() { return instructions_; }
    const NodeList<BasicBlock*>& predecessors() const { return predecessors_; }
    const NodeList<BasicBlock*>& successors() const { return successors_; }
};

} // namespace citu

#endif // CITU_BASIC_BLOCK_HPP

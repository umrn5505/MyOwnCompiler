#ifndef CITU_DATA_FLOW_HPP
#define CITU_DATA_FLOW_HPP

#include "../common/node_list.hpp"
#include "../ir/basic_block.hpp"
#include "../ir/cfg.hpp"
#include "../ir/tac.hpp"
#include <cstdint>
#include <string>

namespace citu {

// ============================================================================
// BitVector — Custom Fixed-Capacity Dynamic Bitset (No STL bitset/vector)
// Stores bits packed into 64-bit words for fast O(N/64) data-flow set ops
// (union, difference, equality) during CFG liveness analysis.
// ============================================================================
class BitVector {
private:
    uint64_t* words_;
    size_t    numBits_;
    size_t    numWords_;

public:
    explicit BitVector(size_t numBits = 0);
    BitVector(const BitVector& other);
    BitVector& operator=(const BitVector& other);
    ~BitVector();

    void reset(size_t numBits);
    void clearAll();

    void set(size_t bit);
    void clear(size_t bit);
    bool test(size_t bit) const;

    // this = this U other; returns true if any bit changed
    bool unionWith(const BitVector& other);

    // Returns (this \ other) as a new BitVector
    BitVector difference(const BitVector& other) const;

    bool equals(const BitVector& other) const;
    size_t count() const;
    size_t size() const { return numBits_; }
};

// ============================================================================
// BlockLiveness — Data-Flow Sets (USE, DEF, IN, OUT) for One BasicBlock
// ============================================================================
struct BlockLiveness {
    const BasicBlock* block;
    BitVector         use; // variables read before any write in this block
    BitVector         def; // variables written in this block
    BitVector         in;  // variables live upon entering this block
    BitVector         out; // variables live upon exiting this block

    BlockLiveness() : block(nullptr), use(0), def(0), in(0), out(0) {}
    BlockLiveness(const BasicBlock* blk, size_t numVars)
        : block(blk), use(numVars), def(numVars), in(numVars), out(numVars) {}
};

// ============================================================================
// LivenessInfo — Complete CFG Liveness Result for One Function
// Maps every variable/temporary name to a compact integer bit ID [0..V-1]
// and stores USE[B], DEF[B], IN[B], OUT[B] for every BasicBlock B.
// ============================================================================
class LivenessInfo {
private:
    NodeList<std::string>   varNames_;
    NodeList<BlockLiveness> blockData_;
    int                     iterations_;

public:
    LivenessInfo() : varNames_(), blockData_(), iterations_(0) {}

    int getOrAddVar(const std::string& name);
    int findVarId(const std::string& name) const;
    int findBlockIndex(const BasicBlock* blk) const;

    void initBlocks(const CFG* cfg);
    void setIterations(int iters) { iterations_ = iters; }

    size_t varCount() const { return varNames_.size(); }
    size_t blockCount() const { return blockData_.size(); }
    int iterations() const { return iterations_; }
    const std::string& varName(size_t id) const { return varNames_[id]; }

    BlockLiveness& block(size_t idx) { return blockData_[idx]; }
    const BlockLiveness& block(size_t idx) const { return blockData_[idx]; }

    // Convenience queries for optimizers & QA tests
    bool isLiveIn(const BasicBlock* blk, const std::string& var) const;
    bool isLiveOut(const BasicBlock* blk, const std::string& var) const;
    NodeList<std::string> liveInNames(const BasicBlock* blk) const;
    NodeList<std::string> liveOutNames(const BasicBlock* blk) const;
    std::string format() const;
};

// ============================================================================
// DataFlowAnalyzer — Backward CFG Liveness Data-Flow Engine (Sub-Phase 6.2)
// Computes:
//   OUT[B] = Union_{S in succ(B)} IN[S]   (plus persistent/static vars at EXIT)
//   IN[B]  = USE[B] U (OUT[B] - DEF[B])
// Iterated until fixed point.
// ============================================================================
class DataFlowAnalyzer {
public:
    // Extract exact read operands (outUses) and defined variable (outDef) for one TAC quadruple
    static void getInstructionUseDef(const Quadruple& q,
                                     NodeList<std::string>& outUses,
                                     std::string& outDef);

    // Run full backward liveness analysis on a function's CFG
    static LivenessInfo analyzeLiveness(const CFG* cfg);
};

} // namespace citu

#endif // CITU_DATA_FLOW_HPP

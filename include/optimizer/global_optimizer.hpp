#ifndef CITU_GLOBAL_OPTIMIZER_HPP
#define CITU_GLOBAL_OPTIMIZER_HPP

#include "../ir/basic_block.hpp"
#include "../ir/cfg.hpp"
#include "data_flow.hpp"
#include <string>

namespace citu {

// ============================================================================
// GlobalOptStats — Counters for CFG-Wide Optimizations (Sub-Phase 6.2)
// ============================================================================
struct GlobalOptStats {
    int branchesFolded;
    int deadInstructionsRemoved;
    int blocksPruned;
    int livenessRuns;

    GlobalOptStats()
        : branchesFolded(0),
          deadInstructionsRemoved(0),
          blocksPruned(0),
          livenessRuns(0) {}

    int totalChanges() const {
        return branchesFolded + deadInstructionsRemoved + blocksPruned;
    }
};

// ============================================================================
// GlobalOptimizer — CFG-Wide Data-Flow Optimizer (Sub-Phase 6.2)
// Uses DataFlowAnalyzer's backward liveness (IN[B] / OUT[B]) to perform:
//   1. Constant Branch Folding (IF_FALSE/IF_TRUE on constant bool -> GOTO)
//   2. Unreachable Basic Block Pruning (BFS from entry B0)
//   3. Liveness-Driven Dead Code Elimination (removes dead temporaries,
//      dead/overwritten local variable writes, and self-copies while
//      preserving CALL, PARAM, RETURN, []=, jumps, and static locals)
// ============================================================================
class GlobalOptimizer {
private:
    GlobalOptStats stats_;

    static bool isSideEffectFreeOp(const std::string& op);

public:
    GlobalOptimizer() : stats_() {}

    void resetStats() { stats_ = GlobalOptStats(); }
    const GlobalOptStats& stats() const { return stats_; }

    // Fold constant conditional jumps into unconditional GOTOs and detach dead edges
    bool foldConstantBranches(CFG* cfg);

    // Prune blocks unreachable from entryBlock B0
    bool pruneUnreachableBlocks(CFG* cfg);

    // Backward instruction-level DCE powered by CFG Liveness (IN[B] / OUT[B])
    bool eliminateDeadCode(CFG* cfg);

    // Run one full global sweep (branch folding -> block pruning -> iterated liveness DCE)
    bool optimizeCFG(CFG* cfg);
};

} // namespace citu

#endif // CITU_GLOBAL_OPTIMIZER_HPP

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
    int invariantsHoisted;
    int preHeadersCreated;
    int livenessRuns;

    GlobalOptStats()
        : branchesFolded(0),
          deadInstructionsRemoved(0),
          blocksPruned(0),
          invariantsHoisted(0),
          preHeadersCreated(0),
          livenessRuns(0) {}

    int totalChanges() const {
        return branchesFolded + deadInstructionsRemoved +
               blocksPruned + invariantsHoisted;
    }
};

// ============================================================================
// GlobalOptimizer — CFG-Wide Data-Flow & Loop Optimizer (Sub-Phases 6.2 & 6.3)
// Uses DataFlowAnalyzer's liveness (IN/OUT) and dominators (DOM) to perform:
//   1. Constant Branch Folding (IF_FALSE/IF_TRUE on constant bool -> GOTO)
//   2. Unreachable Basic Block Pruning (BFS from entry B0)
//   3. Liveness-Driven Dead Code Elimination
//   4. Loop-Invariant Code Motion (LICM) with PREHEADER insertion
// ============================================================================
class GlobalOptimizer {
private:
    GlobalOptStats stats_;

    static bool isSideEffectFreeOp(const std::string& op);
    static bool isPureHoistableOp(const std::string& op);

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

    // Sub-Phase 6.3: Detect natural loops and hoist pure loop-invariant TAC into PREHEADERs
    bool hoistLoopInvariants(CFG* cfg);

    // Run one full global sweep (branch folding -> pruning -> LICM -> iterated liveness DCE)
    bool optimizeCFG(CFG* cfg);
};

} // namespace citu

#endif // CITU_GLOBAL_OPTIMIZER_HPP

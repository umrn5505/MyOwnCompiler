#ifndef CITU_IR_OPTIMIZER_HPP
#define CITU_IR_OPTIMIZER_HPP

#include "../common/node_list.hpp"
#include "../ir/basic_block.hpp"
#include "../ir/cfg.hpp"
#include "../ir/tac.hpp"
#include "local_optimizer.hpp"
#include <string>

namespace citu {

// ============================================================================
// OptStats — Aggregate Counters Across All IR Optimization Passes
// ============================================================================
struct OptStats {
    int constantsFolded;
    int algebraicSimplifications;
    int strengthReductions;
    int constantsPropagated;
    int copiesPropagated;
    int branchesFolded;
    int deadInstructionsRemoved;
    int blocksPruned;
    int passesRun;

    OptStats()
        : constantsFolded(0),
          algebraicSimplifications(0),
          strengthReductions(0),
          constantsPropagated(0),
          copiesPropagated(0),
          branchesFolded(0),
          deadInstructionsRemoved(0),
          blocksPruned(0),
          passesRun(0) {}

    int totalChanges() const {
        return constantsFolded + algebraicSimplifications + strengthReductions +
               constantsPropagated + copiesPropagated +
               branchesFolded + deadInstructionsRemoved + blocksPruned;
    }

    std::string summary() const;
};

// ============================================================================
// IROptimizer — Machine-Independent Pass Manager on Direct CFG + TAC
// Coordinates:
//   - LocalOptimizer (Sub-Phase 6.1): intra-block constant folding, constant &
//     copy propagation, algebraic simplification, and peephole strength reduction.
//   - CFG-level cleanup passes (to be extended in Sub-Phases 6.2 & 6.3 with
//     DataFlowAnalyzer liveness IN/OUT, global DCE, and LICM).
// ============================================================================
class IROptimizer {
private:
    OptStats       stats_;
    LocalOptimizer localOpt_;

    static bool isTempName(const std::string& s);
    static bool isSideEffectFreeOp(const std::string& op);

    bool foldConstantBranches(CFG* cfg);
    bool eliminateDeadCode(CFG* cfg);
    void optimizeFunction(CFG* cfg);

public:
    IROptimizer() : stats_(), localOpt_() {}

    // Run machine-independent optimizations in-place over all function CFGs
    void optimize(IRProgram& program);

    const OptStats& stats() const { return stats_; }
};

} // namespace citu

#endif // CITU_IR_OPTIMIZER_HPP

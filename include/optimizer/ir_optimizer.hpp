#ifndef CITU_IR_OPTIMIZER_HPP
#define CITU_IR_OPTIMIZER_HPP

#include "../ir/cfg.hpp"
#include "global_optimizer.hpp"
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
    int invariantsHoisted;
    int preHeadersCreated;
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
          invariantsHoisted(0),
          preHeadersCreated(0),
          passesRun(0) {}

    int totalChanges() const {
        return constantsFolded + algebraicSimplifications + strengthReductions +
               constantsPropagated + copiesPropagated +
               branchesFolded + deadInstructionsRemoved +
               blocksPruned + invariantsHoisted;
    }

    std::string summary() const;
};

// ============================================================================
// IROptimizer — Machine-Independent Pass Manager on Direct CFG + TAC
// Coordinates:
//   - LocalOptimizer  (Sub-Phase 6.1): intra-block constant folding, constant &
//     copy propagation, algebraic simplification, and peephole strength reduction.
//   - GlobalOptimizer (Sub-Phase 6.2): DataFlowAnalyzer liveness IN/OUT,
//     backward instruction-level DCE, constant branch folding & block pruning.
//   - Loop optimizations / LICM (Sub-Phase 6.3, next).
// ============================================================================
class IROptimizer {
private:
    OptStats        stats_;
    LocalOptimizer  localOpt_;
    GlobalOptimizer globalOpt_;

    void optimizeFunction(CFG* cfg);

public:
    IROptimizer() : stats_(), localOpt_(), globalOpt_() {}

    // Run machine-independent optimizations in-place over all function CFGs
    void optimize(IRProgram& program);

    const OptStats& stats() const { return stats_; }
};

} // namespace citu

#endif // CITU_IR_OPTIMIZER_HPP

#include "../../include/optimizer/ir_optimizer.hpp"

#include <sstream>

namespace citu {

std::string OptStats::summary() const {
    std::ostringstream out;
    out << constantsFolded << " constants folded, "
        << algebraicSimplifications << " algebraic simplifications, "
        << strengthReductions << " strength reductions, "
        << constantsPropagated << " constants propagated, "
        << copiesPropagated << " copies propagated, "
        << branchesFolded << " branches folded, "
        << deadInstructionsRemoved << " dead instrs removed, "
        << blocksPruned << " blocks pruned, "
        << invariantsHoisted << " loop invariants hoisted ("
        << passesRun << " pass(es))";
    return out.str();
}

void IROptimizer::optimizeFunction(CFG* cfg) {
    if (cfg == nullptr) return;

    int round = 0;
    while (round < 8) {
        ++round;
        bool roundChanged = false;

        // Sub-Phase 6.1: Intra-block local optimizations
        if (localOpt_.optimizeCFG(cfg)) {
            roundChanged = true;
        }

        // Sub-Phase 6.2: CFG-wide branch folding, block pruning & liveness DCE
        if (globalOpt_.optimizeCFG(cfg)) {
            roundChanged = true;
        }

        if (!roundChanged) {
            break;
        }
    }
}

void IROptimizer::optimize(IRProgram& program) {
    stats_ = OptStats();
    localOpt_.resetStats();
    globalOpt_.resetStats();
    ++stats_.passesRun;

    NodeList<CFG*>& funcs = program.functions();
    for (size_t i = 0; i < funcs.size(); ++i) {
        optimizeFunction(funcs[i]);
    }

    const LocalOptStats& ls = localOpt_.stats();
    stats_.constantsFolded = ls.constantsFolded;
    stats_.algebraicSimplifications = ls.algebraicSimplifications;
    stats_.strengthReductions = ls.strengthReductions;
    stats_.constantsPropagated = ls.constantsPropagated;
    stats_.copiesPropagated = ls.copiesPropagated;

    const GlobalOptStats& gs = globalOpt_.stats();
    stats_.branchesFolded = gs.branchesFolded;
    stats_.deadInstructionsRemoved = gs.deadInstructionsRemoved;
    stats_.blocksPruned = gs.blocksPruned;
    stats_.invariantsHoisted = gs.invariantsHoisted;
    stats_.preHeadersCreated = gs.preHeadersCreated;
}

} // namespace citu

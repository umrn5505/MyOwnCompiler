#include "../../include/optimizer/ir_optimizer.hpp"

#include <cctype>
#include <sstream>

namespace citu {

// ============================================================================
// OptStats
// ============================================================================
std::string OptStats::summary() const {
    std::ostringstream out;
    out << constantsFolded << " constants folded, "
        << algebraicSimplifications << " algebraic simplifications, "
        << strengthReductions << " strength reductions, "
        << constantsPropagated << " constants propagated, "
        << copiesPropagated << " copies propagated, "
        << branchesFolded << " branches folded, "
        << deadInstructionsRemoved << " dead instrs removed, "
        << blocksPruned << " blocks pruned ("
        << passesRun << " pass(es))";
    return out.str();
}

// ============================================================================
// Helpers
// ============================================================================
bool IROptimizer::isTempName(const std::string& s) {
    if (s.size() < 2 || s[0] != 't') return false;
    for (size_t i = 1; i < s.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) {
            return false;
        }
    }
    return true;
}

bool IROptimizer::isSideEffectFreeOp(const std::string& op) {
    return op != "CALL" && op != "PARAM" && op != "RETURN" &&
           op != "[]=" && op != "GOTO" &&
           op != "IF_FALSE_GOTO" && op != "IF_TRUE_GOTO";
}

// ============================================================================
// Constant Branch Folding
// ============================================================================
bool IROptimizer::foldConstantBranches(CFG* cfg) {
    if (cfg == nullptr) return false;
    bool changed = false;
    const NodeList<BasicBlock*>& blocks = cfg->blocks();

    for (size_t b = 0; b < blocks.size(); ++b) {
        BasicBlock* blk = blocks[b];
        NodeList<Quadruple>& insns = blk->instructions();
        if (insns.empty()) continue;

        Quadruple& last = insns[insns.size() - 1];
        if (last.op != "IF_FALSE_GOTO" && last.op != "IF_TRUE_GOTO") {
            continue;
        }

        bool condVal = false;
        if (!LocalOptimizer::isBoolLiteral(last.arg1, condVal)) {
            continue;
        }

        bool branchTaken = (last.op == "IF_FALSE_GOTO") ? (!condVal) : condVal;
        BasicBlock* targetBlk = cfg->findBlockByLabel(last.result);

        if (branchTaken) {
            last = Quadruple("GOTO", "", "", last.result);
            NodeList<BasicBlock*> toDisconnect;
            const NodeList<BasicBlock*>& succs = blk->successors();
            for (size_t s = 0; s < succs.size(); ++s) {
                if (succs[s] != targetBlk) {
                    toDisconnect.push_back(succs[s]);
                }
            }
            for (size_t d = 0; d < toDisconnect.size(); ++d) {
                cfg->disconnect(blk, toDisconnect[d]);
            }
            ++stats_.branchesFolded;
            changed = true;
        } else {
            BasicBlock* fallthrough = nullptr;
            const NodeList<BasicBlock*>& succs = blk->successors();
            for (size_t s = 0; s < succs.size(); ++s) {
                if (succs[s] != targetBlk) {
                    fallthrough = succs[s];
                    break;
                }
            }
            if (targetBlk != nullptr && targetBlk != fallthrough) {
                cfg->disconnect(blk, targetBlk);
            }
            if (fallthrough != nullptr) {
                last = Quadruple("GOTO", "", "", fallthrough->label());
            } else {
                insns.pop_back();
            }
            ++stats_.branchesFolded;
            changed = true;
        }
    }

    return changed;
}

// ============================================================================
// Dead Code Elimination (Unused Temporaries & Redundant Self-Copies)
// ============================================================================
bool IROptimizer::eliminateDeadCode(CFG* cfg) {
    if (cfg == nullptr) return false;
    const NodeList<BasicBlock*>& blocks = cfg->blocks();

    NodeList<std::string> usedOperands;
    auto markUsed = [&](const std::string& name) {
        if (name.empty() || LocalOptimizer::isAnyLiteral(name)) return;
        for (size_t i = 0; i < usedOperands.size(); ++i) {
            if (usedOperands[i] == name) return;
        }
        usedOperands.push_back(name);
    };
    auto isUsed = [&](const std::string& name) -> bool {
        for (size_t i = 0; i < usedOperands.size(); ++i) {
            if (usedOperands[i] == name) return true;
        }
        return false;
    };

    for (size_t b = 0; b < blocks.size(); ++b) {
        const NodeList<Quadruple>& insns = blocks[b]->instructions();
        for (size_t i = 0; i < insns.size(); ++i) {
            const Quadruple& q = insns[i];
            const std::string& op = q.op;
            if (op == "=" || op == "neg" || op == "not" ||
                op == "IF_FALSE_GOTO" || op == "IF_TRUE_GOTO" ||
                op == "PARAM" || op == "RETURN") {
                markUsed(q.arg1);
            } else if (op == "[]=") {
                markUsed(q.arg1);
                markUsed(q.arg2);
            } else if (op == "=[]") {
                markUsed(q.arg2);
            } else if (op != "GOTO" && op != "CALL") {
                markUsed(q.arg1);
                markUsed(q.arg2);
            }
        }
    }

    bool changed = false;
    for (size_t b = 0; b < blocks.size(); ++b) {
        NodeList<Quadruple>& insns = blocks[b]->instructions();
        NodeList<Quadruple> kept;
        for (size_t i = 0; i < insns.size(); ++i) {
            const Quadruple& q = insns[i];
            bool isSelfCopy = (q.op == "=" && !q.result.empty() && q.result == q.arg1);
            bool isDeadTemp = isSideEffectFreeOp(q.op) &&
                              isTempName(q.result) &&
                              !isUsed(q.result);
            if (isSelfCopy || isDeadTemp) {
                ++stats_.deadInstructionsRemoved;
                changed = true;
            } else {
                kept.push_back(q);
            }
        }
        if (kept.size() != insns.size()) {
            insns.clear();
            for (size_t i = 0; i < kept.size(); ++i) {
                insns.push_back(kept[i]);
            }
        }
    }

    return changed;
}

// ============================================================================
// Pass Orchestration per Function CFG
// ============================================================================
void IROptimizer::optimizeFunction(CFG* cfg) {
    if (cfg == nullptr) return;

    int round = 0;
    while (round < 8) {
        ++round;
        bool roundChanged = false;

        // Sub-Phase 6.1: Intra-block local optimizations (folding, propagation, algebraic, strength)
        if (localOpt_.optimizeCFG(cfg)) {
            roundChanged = true;
        }

        // CFG branch folding & unreachable block pruning
        if (foldConstantBranches(cfg)) {
            roundChanged = true;
        }

        int pruned = cfg->pruneUnreachableBlocks();
        if (pruned > 0) {
            stats_.blocksPruned += pruned;
            roundChanged = true;
        }

        while (eliminateDeadCode(cfg)) {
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
    ++stats_.passesRun;

    NodeList<CFG*>& funcs = program.functions();
    for (size_t i = 0; i < funcs.size(); ++i) {
        optimizeFunction(funcs[i]);
    }

    // Aggregate LocalOptimizer statistics into OptStats
    const LocalOptStats& ls = localOpt_.stats();
    stats_.constantsFolded = ls.constantsFolded;
    stats_.algebraicSimplifications = ls.algebraicSimplifications;
    stats_.strengthReductions = ls.strengthReductions;
    stats_.constantsPropagated = ls.constantsPropagated;
    stats_.copiesPropagated = ls.copiesPropagated;
}

} // namespace citu

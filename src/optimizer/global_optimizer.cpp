#include "../../include/optimizer/global_optimizer.hpp"
#include "../../include/optimizer/local_optimizer.hpp"

namespace citu {

bool GlobalOptimizer::isSideEffectFreeOp(const std::string& op) {
    return op != "CALL" && op != "PARAM" && op != "RETURN" &&
           op != "[]=" && op != "GOTO" &&
           op != "IF_FALSE_GOTO" && op != "IF_TRUE_GOTO";
}

// ============================================================================
// Constant Branch Folding
// ============================================================================
bool GlobalOptimizer::foldConstantBranches(CFG* cfg) {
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
// Unreachable Basic Block Pruning
// ============================================================================
bool GlobalOptimizer::pruneUnreachableBlocks(CFG* cfg) {
    if (cfg == nullptr) return false;
    int pruned = cfg->pruneUnreachableBlocks();
    if (pruned > 0) {
        stats_.blocksPruned += pruned;
        return true;
    }
    return false;
}

// ============================================================================
// Liveness-Driven Backward Dead Code Elimination
// Uses exact IN[B] / OUT[B] BitVectors from DataFlowAnalyzer::analyzeLiveness.
// ============================================================================
bool GlobalOptimizer::eliminateDeadCode(CFG* cfg) {
    if (cfg == nullptr) return false;

    LivenessInfo liveness = DataFlowAnalyzer::analyzeLiveness(cfg);
    ++stats_.livenessRuns;

    bool changed = false;
    const NodeList<BasicBlock*>& blocks = cfg->blocks();
    NodeList<std::string> uses;
    std::string def;

    for (size_t b = 0; b < blocks.size(); ++b) {
        BasicBlock* blk = blocks[b];
        NodeList<Quadruple>& insns = blk->instructions();
        if (insns.empty()) continue;

        // Start backward walk with live = OUT[B]
        BitVector live = liveness.block(b).out;
        NodeList<bool> keepMask;
        for (size_t i = 0; i < insns.size(); ++i) {
            keepMask.push_back(true);
        }

        for (size_t rev = insns.size(); rev > 0; --rev) {
            size_t idx = rev - 1;
            const Quadruple& q = insns[idx];
            DataFlowAnalyzer::getInstructionUseDef(q, uses, def);

            bool isSelfCopy = (q.op == "=" && !q.result.empty() && q.result == q.arg1);
            bool isDeadDef = false;
            int defId = (!def.empty()) ? liveness.findVarId(def) : -1;

            if (isSideEffectFreeOp(q.op) && defId >= 0 &&
                !live.test(static_cast<size_t>(defId))) {
                isDeadDef = true;
            }

            if (isSelfCopy || isDeadDef) {
                keepMask[idx] = false;
                ++stats_.deadInstructionsRemoved;
                changed = true;
                // Dead instruction does not make its operands live
                continue;
            }

            // Instruction is live: kill def, then mark all uses live above it
            if (defId >= 0) {
                live.clear(static_cast<size_t>(defId));
            }
            for (size_t u = 0; u < uses.size(); ++u) {
                int uId = liveness.findVarId(uses[u]);
                if (uId >= 0) {
                    live.set(static_cast<size_t>(uId));
                }
            }
        }

        // Compact kept instructions in-place
        NodeList<Quadruple> kept;
        for (size_t i = 0; i < insns.size(); ++i) {
            if (keepMask[i]) {
                kept.push_back(insns[i]);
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

bool GlobalOptimizer::optimizeCFG(CFG* cfg) {
    if (cfg == nullptr) return false;
    bool changed = false;

    if (foldConstantBranches(cfg)) {
        changed = true;
    }
    if (pruneUnreachableBlocks(cfg)) {
        changed = true;
    }
    // Iterate liveness DCE to catch multi-block chains of newly dead definitions
    int dceRound = 0;
    while (dceRound < 16 && eliminateDeadCode(cfg)) {
        changed = true;
        ++dceRound;
    }

    return changed;
}

} // namespace citu

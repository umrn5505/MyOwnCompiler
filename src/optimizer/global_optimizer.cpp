#include "../../include/optimizer/global_optimizer.hpp"
#include "../../include/optimizer/local_optimizer.hpp"

namespace citu {

bool GlobalOptimizer::isSideEffectFreeOp(const std::string& op) {
    return op != "CALL" && op != "PARAM" && op != "RETURN" &&
           op != "[]=" && op != "GOTO" &&
           op != "IF_FALSE_GOTO" && op != "IF_TRUE_GOTO";
}

bool GlobalOptimizer::isPureHoistableOp(const std::string& op) {
    // Strictly pure & trap-free operations: excludes '/', '%', CALL, memory reads/writes, jumps
    return op == "+" || op == "-" || op == "*" ||
           op == "neg" || op == "not" || op == "=" ||
           op == "<" || op == "<=" || op == ">" ||
           op == ">=" || op == "==" || op == "!=";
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

// ============================================================================
// Sub-Phase 6.3: Loop-Invariant Code Motion (LICM)
// Identifies pure, trap-free loop-invariant instructions in natural loops
// (sorted innermost to outermost) and hoists them into a loop PREHEADER block.
// ============================================================================
namespace {

struct VarDefCount {
    std::string name;
    int         count;

    VarDefCount() : name(""), count(0) {}
    VarDefCount(const std::string& n, int c) : name(n), count(c) {}
};

struct HoistCandidate {
    BasicBlock* block;
    size_t      insnIndex;
    std::string defName;
    Quadruple   quad;

    HoistCandidate() : block(nullptr), insnIndex(0), defName(""), quad() {}
    HoistCandidate(BasicBlock* b, size_t idx, const std::string& d, const Quadruple& q)
        : block(b), insnIndex(idx), defName(d), quad(q) {}
};

int getDefCount(const NodeList<VarDefCount>& counts, const std::string& name) {
    for (size_t i = 0; i < counts.size(); ++i) {
        if (counts[i].name == name) return counts[i].count;
    }
    return 0;
}

void incrementDefCount(NodeList<VarDefCount>& counts, const std::string& name) {
    for (size_t i = 0; i < counts.size(); ++i) {
        if (counts[i].name == name) {
            ++counts[i].count;
            return;
        }
    }
    counts.push_back(VarDefCount(name, 1));
}

bool isPersistentVar(const CFG* cfg, const std::string& name) {
    const NodeList<std::string>& persistent = cfg->persistentVars();
    for (size_t i = 0; i < persistent.size(); ++i) {
        if (persistent[i] == name) return true;
    }
    return false;
}

} // namespace

bool GlobalOptimizer::hoistLoopInvariants(CFG* cfg) {
    if (cfg == nullptr) return false;

    NodeList<NaturalLoop> loops = DataFlowAnalyzer::findNaturalLoops(cfg);
    if (loops.empty()) return false;

    DominatorInfo dom = DataFlowAnalyzer::computeDominators(cfg);
    LivenessInfo liveness = DataFlowAnalyzer::analyzeLiveness(cfg);

    NodeList<std::string> uses;
    std::string def;

    // Process loops from innermost to outermost; stop & return true after modifying
    // a loop so the caller refreshes dominators and liveness cleanly for outer loops.
    for (size_t lIdx = 0; lIdx < loops.size(); ++lIdx) {
        const NaturalLoop& loop = loops[lIdx];
        BasicBlock* header = loop.header;
        if (header == nullptr) continue;

        // Collect outside predecessors of header
        NodeList<BasicBlock*> outsidePreds;
        const NodeList<BasicBlock*>& hPreds = header->predecessors();
        for (size_t p = 0; p < hPreds.size(); ++p) {
            if (!loop.contains(hPreds[p])) {
                outsidePreds.push_back(hPreds[p]);
            }
        }
        if (outsidePreds.empty()) continue;

        // Collect loop exit blocks (blocks inside loop with a successor outside)
        // and external exit targets (blocks outside loop targeted from inside)
        NodeList<BasicBlock*> exitSourceBlocks;
        NodeList<BasicBlock*> exitTargetBlocks;
        for (size_t b = 0; b < loop.body.size(); ++b) {
            BasicBlock* blk = loop.body[b];
            const NodeList<BasicBlock*>& succs = blk->successors();
            bool hasExternalSucc = false;
            for (size_t s = 0; s < succs.size(); ++s) {
                if (!loop.contains(succs[s])) {
                    hasExternalSucc = true;
                    bool seen = false;
                    for (size_t e = 0; e < exitTargetBlocks.size(); ++e) {
                        if (exitTargetBlocks[e] == succs[s]) seen = true;
                    }
                    if (!seen) exitTargetBlocks.push_back(succs[s]);
                }
            }
            if (hasExternalSucc) {
                exitSourceBlocks.push_back(blk);
            }
        }

        // Count definitions of every variable inside this loop
        NodeList<VarDefCount> defCounts;
        for (size_t b = 0; b < loop.body.size(); ++b) {
            const NodeList<Quadruple>& insns = loop.body[b]->instructions();
            for (size_t i = 0; i < insns.size(); ++i) {
                DataFlowAnalyzer::getInstructionUseDef(insns[i], uses, def);
                if (!def.empty()) {
                    incrementDefCount(defCounts, def);
                }
            }
        }

        // Iteratively discover hoistable loop-invariant instructions in dependency order
        NodeList<HoistCandidate> hoistList;
        auto isAlreadyHoisted = [&](const BasicBlock* blk, size_t idx) -> bool {
            for (size_t h = 0; h < hoistList.size(); ++h) {
                if (hoistList[h].block == blk && hoistList[h].insnIndex == idx) return true;
            }
            return false;
        };
        auto findHoistedDefBlock = [&](const std::string& varName) -> const BasicBlock* {
            for (size_t h = 0; h < hoistList.size(); ++h) {
                if (hoistList[h].defName == varName) return hoistList[h].block;
            }
            return nullptr;
        };

        bool foundMore = true;
        while (foundMore) {
            foundMore = false;
            for (size_t b = 0; b < loop.body.size(); ++b) {
                BasicBlock* blk = loop.body[b];
                const NodeList<Quadruple>& insns = blk->instructions();

                for (size_t i = 0; i < insns.size(); ++i) {
                    if (isAlreadyHoisted(blk, i)) continue;
                    const Quadruple& q = insns[i];
                    if (!isPureHoistableOp(q.op)) continue;

                    DataFlowAnalyzer::getInstructionUseDef(q, uses, def);
                    if (def.empty()) continue;

                    // Must be defined uniquely inside the loop and not be a static local
                    if (getDefCount(defCounts, def) != 1) continue;
                    if (isPersistentVar(cfg, def)) continue;

                    // Check every operand is invariant (not defined in loop, or already hoisted)
                    bool operandsInvariant = true;
                    for (size_t u = 0; u < uses.size(); ++u) {
                        if (uses[u] == def) {
                            operandsInvariant = false;
                            break;
                        }
                        int dc = getDefCount(defCounts, uses[u]);
                        if (dc > 0) {
                            const BasicBlock* defBlk = findHoistedDefBlock(uses[u]);
                            if (defBlk == nullptr || !dom.dominates(defBlk, blk)) {
                                operandsInvariant = false;
                                break;
                            }
                        }
                    }
                    if (!operandsInvariant) continue;

                    // Ensure def is not read before this instruction in blk, and blk
                    // dominates every block in the loop that uses def
                    bool safeForAllUses = true;
                    NodeList<std::string> scanUses;
                    std::string scanDef;
                    for (size_t prev = 0; prev < i; ++prev) {
                        DataFlowAnalyzer::getInstructionUseDef(insns[prev], scanUses, scanDef);
                        for (size_t su = 0; su < scanUses.size(); ++su) {
                            if (scanUses[su] == def) {
                                safeForAllUses = false;
                                break;
                            }
                        }
                        if (!safeForAllUses) break;
                    }
                    if (!safeForAllUses) continue;

                    for (size_t ob = 0; ob < loop.body.size() && safeForAllUses; ++ob) {
                        BasicBlock* otherBlk = loop.body[ob];
                        if (otherBlk == blk) continue;
                        const NodeList<Quadruple>& oInsns = otherBlk->instructions();
                        for (size_t oi = 0; oi < oInsns.size(); ++oi) {
                            DataFlowAnalyzer::getInstructionUseDef(oInsns[oi], scanUses, scanDef);
                            for (size_t su = 0; su < scanUses.size(); ++su) {
                                if (scanUses[su] == def && !dom.dominates(blk, otherBlk)) {
                                    safeForAllUses = false;
                                    break;
                                }
                            }
                            if (!safeForAllUses) break;
                        }
                    }
                    if (!safeForAllUses) continue;

                    // Exit safety: def is dead at all loop exits OR blk dominates all loop exits
                    bool liveOnAnyExit = false;
                    for (size_t e = 0; e < exitTargetBlocks.size(); ++e) {
                        if (liveness.isLiveIn(exitTargetBlocks[e], def)) {
                            liveOnAnyExit = true;
                            break;
                        }
                    }
                    if (liveOnAnyExit) {
                        bool domAllExits = true;
                        for (size_t e = 0; e < exitSourceBlocks.size(); ++e) {
                            if (!dom.dominates(blk, exitSourceBlocks[e])) {
                                domAllExits = false;
                                break;
                            }
                        }
                        if (!domAllExits) continue;
                    }

                    // Safe to hoist!
                    hoistList.push_back(HoistCandidate(blk, i, def, q));
                    foundMore = true;
                }
            }
        }

        if (hoistList.empty()) {
            continue;
        }

        // Reuse existing PREHEADER if header already has one, else insert a new PREHEADER
        BasicBlock* preHeader = nullptr;
        if (outsidePreds.size() == 1 && outsidePreds[0]->isPreHeader()) {
            preHeader = outsidePreds[0];
        } else {
            preHeader = cfg->insertPreHeader(header, outsidePreds);
            if (preHeader == nullptr) continue;
            ++stats_.preHeadersCreated;
        }

        // Insert hoisted instructions into preHeader right before its terminating GOTO
        NodeList<Quadruple>& phInsns = preHeader->instructions();
        Quadruple savedGoto;
        bool hadGoto = false;
        if (!phInsns.empty() && phInsns.back().op == "GOTO") {
            savedGoto = phInsns.back();
            phInsns.pop_back();
            hadGoto = true;
        }
        for (size_t h = 0; h < hoistList.size(); ++h) {
            phInsns.push_back(hoistList[h].quad);
            ++stats_.invariantsHoisted;
        }
        if (hadGoto) {
            phInsns.push_back(savedGoto);
        }

        // Remove hoisted instructions from their original loop blocks
        for (size_t b = 0; b < loop.body.size(); ++b) {
            BasicBlock* blk = loop.body[b];
            NodeList<Quadruple>& insns = blk->instructions();
            NodeList<Quadruple> kept;
            for (size_t i = 0; i < insns.size(); ++i) {
                if (!isAlreadyHoisted(blk, i)) {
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

        return true;
    }

    return false;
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
    // Iterate LICM so hoisted invariants can cascade out of nested loops
    int licmRound = 0;
    while (licmRound < 16 && hoistLoopInvariants(cfg)) {
        changed = true;
        ++licmRound;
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

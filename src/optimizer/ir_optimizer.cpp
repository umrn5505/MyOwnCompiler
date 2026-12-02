#include "../../include/optimizer/ir_optimizer.hpp"

#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace citu {

// ============================================================================
// OptStats
// ============================================================================
std::string OptStats::summary() const {
    std::ostringstream out;
    out << constantsFolded << " constants folded, "
        << algebraicSimplifications << " algebraic simplifications, "
        << constantsPropagated << " constants propagated, "
        << copiesPropagated << " copies propagated, "
        << branchesFolded << " branches folded, "
        << deadInstructionsRemoved << " dead instrs removed, "
        << blocksPruned << " blocks pruned ("
        << passesRun << " pass(es))";
    return out.str();
}

// ============================================================================
// OptBindingTable
// ============================================================================
void OptBindingTable::set(const std::string& key,
                          const std::string& value,
                          bool isConstant) {
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].key == key) {
            entries_[i].value = value;
            entries_[i].isConstant = isConstant;
            return;
        }
    }
    entries_.push_back(OptBinding(key, value, isConstant));
}

const OptBinding* OptBindingTable::find(const std::string& key) const {
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].key == key) {
            return &entries_[i];
        }
    }
    return nullptr;
}

void OptBindingTable::invalidate(const std::string& name) {
    if (name.empty()) return;
    NodeList<OptBinding> kept;
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].key != name && entries_[i].value != name) {
            kept.push_back(entries_[i]);
        }
    }
    entries_.clear();
    for (size_t i = 0; i < kept.size(); ++i) {
        entries_.push_back(kept[i]);
    }
}

// ============================================================================
// Literal Parsing & Formatting Helpers
// ============================================================================
bool IROptimizer::isIntLiteral(const std::string& s, long long& outVal) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[0] == '-') {
        if (s.size() == 1) return false;
        i = 1;
    }
    for (; i < s.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) {
            return false;
        }
    }
    try {
        outVal = std::stoll(s);
        return true;
    } catch (...) {
        return false;
    }
}

bool IROptimizer::isFloatLiteral(const std::string& s, double& outVal) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[0] == '-') {
        if (s.size() == 1) return false;
        i = 1;
    }
    bool sawDot = false;
    bool sawDigit = false;
    for (; i < s.size(); ++i) {
        char ch = s[i];
        if (ch == '.') {
            if (sawDot) return false;
            sawDot = true;
        } else if (std::isdigit(static_cast<unsigned char>(ch))) {
            sawDigit = true;
        } else {
            return false;
        }
    }
    if (!sawDot || !sawDigit) return false;
    try {
        outVal = std::stod(s);
        return true;
    } catch (...) {
        return false;
    }
}

bool IROptimizer::isBoolLiteral(const std::string& s, bool& outVal) {
    if (s == "true") {
        outVal = true;
        return true;
    }
    if (s == "false") {
        outVal = false;
        return true;
    }
    return false;
}

bool IROptimizer::isAnyLiteral(const std::string& s) {
    if (s.empty()) return false;
    if (s.front() == '"' || s.front() == '\'') return true;
    long long iv = 0;
    double dv = 0.0;
    bool bv = false;
    return isIntLiteral(s, iv) || isFloatLiteral(s, dv) || isBoolLiteral(s, bv);
}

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

std::string IROptimizer::formatFloat(double val) {
    if (val == 0.0) {
        return "0.0";
    }
    std::ostringstream out;
    out << std::setprecision(12) << val;
    std::string text = out.str();
    if (text.find('.') == std::string::npos &&
        text.find('e') == std::string::npos &&
        text.find('E') == std::string::npos) {
        text += ".0";
    }
    return text;
}

// ============================================================================
// Pass 1: Constant Folding
// ============================================================================
bool IROptimizer::tryFoldQuadruple(Quadruple& q) {
    const std::string& op = q.op;

    // Unary negation: result = - arg1
    if (op == "neg") {
        long long iv = 0;
        double dv = 0.0;
        if (isIntLiteral(q.arg1, iv)) {
            q = Quadruple("=", std::to_string(-iv), "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        if (isFloatLiteral(q.arg1, dv)) {
            q = Quadruple("=", formatFloat(-dv), "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        return false;
    }

    // Unary logical not: result = not arg1
    if (op == "not") {
        bool bv = false;
        if (isBoolLiteral(q.arg1, bv)) {
            q = Quadruple("=", bv ? "false" : "true", "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        return false;
    }

    // Binary operations require both arg1 and arg2
    if (q.arg1.empty() || q.arg2.empty()) {
        return false;
    }

    // Boolean equality/inequality
    bool b1 = false;
    bool b2 = false;
    if (isBoolLiteral(q.arg1, b1) && isBoolLiteral(q.arg2, b2)) {
        if (op == "==") {
            q = Quadruple("=", (b1 == b2) ? "true" : "false", "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        if (op == "!=") {
            q = Quadruple("=", (b1 != b2) ? "true" : "false", "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        return false;
    }

    // Integer-only folding
    long long i1 = 0;
    long long i2 = 0;
    if (isIntLiteral(q.arg1, i1) && isIntLiteral(q.arg2, i2)) {
        if (op == "+") {
            q = Quadruple("=", std::to_string(i1 + i2), "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        if (op == "-") {
            q = Quadruple("=", std::to_string(i1 - i2), "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        if (op == "*") {
            q = Quadruple("=", std::to_string(i1 * i2), "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        if (op == "/" && i2 != 0) {
            q = Quadruple("=", std::to_string(i1 / i2), "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        if (op == "%" && i2 != 0) {
            q = Quadruple("=", std::to_string(i1 % i2), "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        if (op == "<" || op == "<=" || op == ">" || op == ">=" ||
            op == "==" || op == "!=") {
            bool res = false;
            if (op == "<") res = (i1 < i2);
            else if (op == "<=") res = (i1 <= i2);
            else if (op == ">") res = (i1 > i2);
            else if (op == ">=") res = (i1 >= i2);
            else if (op == "==") res = (i1 == i2);
            else if (op == "!=") res = (i1 != i2);
            q = Quadruple("=", res ? "true" : "false", "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        return false;
    }

    // Floating-point / mixed int-float folding
    double d1 = 0.0;
    double d2 = 0.0;
    bool ok1 = isFloatLiteral(q.arg1, d1) ||
               (isIntLiteral(q.arg1, i1) && ((d1 = static_cast<double>(i1)), true));
    bool ok2 = isFloatLiteral(q.arg2, d2) ||
               (isIntLiteral(q.arg2, i2) && ((d2 = static_cast<double>(i2)), true));

    if (ok1 && ok2) {
        if (op == "+") {
            q = Quadruple("=", formatFloat(d1 + d2), "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        if (op == "-") {
            q = Quadruple("=", formatFloat(d1 - d2), "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        if (op == "*") {
            q = Quadruple("=", formatFloat(d1 * d2), "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        if (op == "/" && d2 != 0.0) {
            q = Quadruple("=", formatFloat(d1 / d2), "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
        if (op == "<" || op == "<=" || op == ">" || op == ">=" ||
            op == "==" || op == "!=") {
            bool res = false;
            if (op == "<") res = (d1 < d2);
            else if (op == "<=") res = (d1 <= d2);
            else if (op == ">") res = (d1 > d2);
            else if (op == ">=") res = (d1 >= d2);
            else if (op == "==") res = (d1 == d2);
            else if (op == "!=") res = (d1 != d2);
            q = Quadruple("=", res ? "true" : "false", "", q.result);
            ++stats_.constantsFolded;
            return true;
        }
    }

    return false;
}

// ============================================================================
// Pass 2: Algebraic Simplification
// ============================================================================
bool IROptimizer::tryAlgebraicSimplify(Quadruple& q) {
    const std::string& op = q.op;
    if (op != "+" && op != "-" && op != "*" && op != "/") {
        return false;
    }

    long long i1 = 0;
    long long i2 = 0;
    bool arg1IsInt = isIntLiteral(q.arg1, i1);
    bool arg2IsInt = isIntLiteral(q.arg2, i2);

    // x + 0 -> x,  0 + x -> x
    if (op == "+") {
        if (arg2IsInt && i2 == 0) {
            q = Quadruple("=", q.arg1, "", q.result);
            ++stats_.algebraicSimplifications;
            return true;
        }
        if (arg1IsInt && i1 == 0) {
            q = Quadruple("=", q.arg2, "", q.result);
            ++stats_.algebraicSimplifications;
            return true;
        }
    }

    // x - 0 -> x,  x - x -> 0
    if (op == "-") {
        if (arg2IsInt && i2 == 0) {
            q = Quadruple("=", q.arg1, "", q.result);
            ++stats_.algebraicSimplifications;
            return true;
        }
        if (!q.arg1.empty() && q.arg1 == q.arg2) {
            q = Quadruple("=", "0", "", q.result);
            ++stats_.algebraicSimplifications;
            return true;
        }
    }

    // x * 1 -> x,  1 * x -> x,  x * 0 -> 0,  0 * x -> 0
    if (op == "*") {
        if (arg2IsInt && i2 == 1) {
            q = Quadruple("=", q.arg1, "", q.result);
            ++stats_.algebraicSimplifications;
            return true;
        }
        if (arg1IsInt && i1 == 1) {
            q = Quadruple("=", q.arg2, "", q.result);
            ++stats_.algebraicSimplifications;
            return true;
        }
        if ((arg2IsInt && i2 == 0) || (arg1IsInt && i1 == 0)) {
            q = Quadruple("=", "0", "", q.result);
            ++stats_.algebraicSimplifications;
            return true;
        }
    }

    // x / 1 -> x
    if (op == "/") {
        if (arg2IsInt && i2 == 1) {
            q = Quadruple("=", q.arg1, "", q.result);
            ++stats_.algebraicSimplifications;
            return true;
        }
    }

    return false;
}

// ============================================================================
// Pass 3: Combined Local Propagation + Folding + Algebraic Simplification
// ============================================================================
bool IROptimizer::optimizeBasicBlockPass(BasicBlock* block) {
    if (block == nullptr) return false;

    bool changed = false;
    OptBindingTable bindings;
    NodeList<Quadruple>& insns = block->instructions();

    auto trySubstitute = [&](std::string& operand) {
        if (operand.empty() || isAnyLiteral(operand)) return;
        const OptBinding* found = bindings.find(operand);
        if (found != nullptr && found->value != operand) {
            operand = found->value;
            if (found->isConstant) {
                ++stats_.constantsPropagated;
            } else {
                ++stats_.copiesPropagated;
            }
            changed = true;
        }
    };

    for (size_t i = 0; i < insns.size(); ++i) {
        Quadruple& q = insns[i];
        const std::string& op = q.op;

        // 1. Substitute known local constant/copy bindings into read operands
        if (op == "=" || op == "neg" || op == "not" ||
            op == "IF_FALSE_GOTO" || op == "IF_TRUE_GOTO" ||
            op == "PARAM" || op == "RETURN") {
            trySubstitute(q.arg1);
        } else if (op == "[]=") {
            // result[arg1] = arg2  (substitute byte offset arg1 and value arg2)
            trySubstitute(q.arg1);
            trySubstitute(q.arg2);
        } else if (op == "=[]") {
            // result = arg1[arg2]  (substitute byte offset arg2; keep base arg1)
            trySubstitute(q.arg2);
        } else if (op != "GOTO" && op != "CALL") {
            // Standard binary operator: result = arg1 op arg2
            trySubstitute(q.arg1);
            trySubstitute(q.arg2);
        }

        // 2. Attempt constant folding, then algebraic simplification
        if (tryFoldQuadruple(q)) {
            changed = true;
        } else if (tryAlgebraicSimplify(q)) {
            changed = true;
        }

        // 3. Update local binding table based on what this instruction writes
        if (q.op == "=") {
            bindings.invalidate(q.result);
            if (!q.result.empty() && !q.arg1.empty() && q.result != q.arg1) {
                bindings.set(q.result, q.arg1, isAnyLiteral(q.arg1));
            }
        } else if (q.op == "CALL") {
            if (!q.result.empty()) {
                bindings.invalidate(q.result);
            }
        } else if (q.op != "GOTO" && q.op != "IF_FALSE_GOTO" &&
                   q.op != "IF_TRUE_GOTO" && q.op != "PARAM" &&
                   q.op != "RETURN" && q.op != "[]=") {
            // Arithmetic, unary, or indexed load '=[]' overwrites q.result
            bindings.invalidate(q.result);
        }
    }

    return changed;
}

// ============================================================================
// Pass 4: Constant Branch Folding
// Rewrites IF_FALSE/IF_TRUE with constant boolean conditions into GOTO and
// disconnects dead CFG edges so Pass 6 can prune unreachable blocks.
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
        if (!isBoolLiteral(last.arg1, condVal)) {
            continue;
        }

        bool branchTaken = (last.op == "IF_FALSE_GOTO") ? (!condVal) : condVal;
        BasicBlock* targetBlk = cfg->findBlockByLabel(last.result);

        if (branchTaken) {
            // Conditional jump is ALWAYS taken -> rewrite to unconditional GOTO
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
            // Conditional jump is NEVER taken -> always follow fallthrough edge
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
// Pass 5: Dead Code Elimination (Unused Temporaries & Redundant Self-Copies)
// ============================================================================
bool IROptimizer::eliminateDeadCode(CFG* cfg) {
    if (cfg == nullptr) return false;
    const NodeList<BasicBlock*>& blocks = cfg->blocks();

    // 1. Collect all operand names read anywhere in this function's CFG
    NodeList<std::string> usedOperands;
    auto markUsed = [&](const std::string& name) {
        if (name.empty() || isAnyLiteral(name)) return;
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

    // 2. Remove dead temporary definitions and redundant self-assignments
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

void IROptimizer::optimizeFunction(CFG* cfg) {
    if (cfg == nullptr) return;

    // Function-wide fixed-point loop combining all 6 passes
    int round = 0;
    while (round < 8) {
        ++round;
        bool roundChanged = false;

        // Passes 1-3: Local constant folding, algebraic simplification, propagation
        const NodeList<BasicBlock*>& blocks = cfg->blocks();
        for (size_t b = 0; b < blocks.size(); ++b) {
            int localIter = 0;
            while (localIter < 16) {
                ++localIter;
                if (optimizeBasicBlockPass(blocks[b])) {
                    roundChanged = true;
                } else {
                    break;
                }
            }
        }

        // Pass 4: Constant branch folding
        if (foldConstantBranches(cfg)) {
            roundChanged = true;
        }

        // Pass 6: Unreachable CFG block pruning
        int pruned = cfg->pruneUnreachableBlocks();
        if (pruned > 0) {
            stats_.blocksPruned += pruned;
            roundChanged = true;
        }

        // Pass 5: Dead code elimination (iterated to catch chained dead temps)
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
    ++stats_.passesRun;

    NodeList<CFG*>& funcs = program.functions();
    for (size_t i = 0; i < funcs.size(); ++i) {
        optimizeFunction(funcs[i]);
    }
}

} // namespace citu

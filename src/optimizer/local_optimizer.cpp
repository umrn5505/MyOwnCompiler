#include "../../include/optimizer/local_optimizer.hpp"

#include <cctype>
#include <iomanip>
#include <sstream>

namespace citu {

// ============================================================================
// LocalBindingTable
// ============================================================================
void LocalBindingTable::set(const std::string& key,
                            const std::string& value,
                            bool isConstant) {
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].key == key) {
            entries_[i].value = value;
            entries_[i].isConstant = isConstant;
            return;
        }
    }
    entries_.push_back(LocalBinding(key, value, isConstant));
}

const LocalBinding* LocalBindingTable::find(const std::string& key) const {
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].key == key) {
            return &entries_[i];
        }
    }
    return nullptr;
}

void LocalBindingTable::invalidate(const std::string& name) {
    if (name.empty()) return;
    NodeList<LocalBinding> kept;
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
// Literal Classification & Formatting Helpers
// ============================================================================
bool LocalOptimizer::isIntLiteral(const std::string& s, long long& outVal) {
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

bool LocalOptimizer::isFloatLiteral(const std::string& s, double& outVal) {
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

bool LocalOptimizer::isBoolLiteral(const std::string& s, bool& outVal) {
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

bool LocalOptimizer::isAnyLiteral(const std::string& s) {
    if (s.empty()) return false;
    if (s.front() == '"' || s.front() == '\'') return true;
    long long iv = 0;
    double dv = 0.0;
    bool bv = false;
    return isIntLiteral(s, iv) || isFloatLiteral(s, dv) || isBoolLiteral(s, bv);
}

std::string LocalOptimizer::formatFloat(double val) {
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
// Constant Folding
// ============================================================================
bool LocalOptimizer::tryFoldQuadruple(Quadruple& q) {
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

    // Binary operations require both operands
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

    // Integer-only folding (with divide/modulo-by-zero guards)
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
// Algebraic Simplification & Peephole Strength Reduction
// ============================================================================
bool LocalOptimizer::tryAlgebraicSimplify(Quadruple& q) {
    const std::string& op = q.op;

    // Boolean equality identities: x == true -> x, x == false -> not x
    if (op == "==" || op == "!=") {
        bool b1 = false;
        bool b2 = false;
        bool arg1IsBool = isBoolLiteral(q.arg1, b1);
        bool arg2IsBool = isBoolLiteral(q.arg2, b2);
        if (arg2IsBool && !arg1IsBool) {
            bool keepDirect = (op == "==" && b2) || (op == "!=" && !b2);
            q = keepDirect ? Quadruple("=", q.arg1, "", q.result)
                           : Quadruple("not", q.arg1, "", q.result);
            ++stats_.algebraicSimplifications;
            return true;
        }
        if (arg1IsBool && !arg2IsBool) {
            bool keepDirect = (op == "==" && b1) || (op == "!=" && !b1);
            q = keepDirect ? Quadruple("=", q.arg2, "", q.result)
                           : Quadruple("not", q.arg2, "", q.result);
            ++stats_.algebraicSimplifications;
            return true;
        }
        return false;
    }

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

    // x * 1 -> x, 1 * x -> x, x * 0 -> 0, 0 * x -> 0, x * 2 / 2 * x -> x + x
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
        if (arg2IsInt && i2 == 2 && !isAnyLiteral(q.arg1)) {
            q = Quadruple("+", q.arg1, q.arg1, q.result);
            ++stats_.strengthReductions;
            return true;
        }
        if (arg1IsInt && i1 == 2 && !isAnyLiteral(q.arg2)) {
            q = Quadruple("+", q.arg2, q.arg2, q.result);
            ++stats_.strengthReductions;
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
// Intra-Block Single Sweep: Propagation -> Folding -> Algebraic/Strength
// ============================================================================
bool LocalOptimizer::runSingleBlockSweep(BasicBlock* block) {
    if (block == nullptr) return false;

    bool changed = false;
    LocalBindingTable bindings;
    NodeList<Quadruple>& insns = block->instructions();

    auto trySubstitute = [&](std::string& operand) {
        if (operand.empty() || isAnyLiteral(operand)) return;
        const LocalBinding* found = bindings.find(operand);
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

        // 1. Substitute active local bindings into read operands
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

        // 2. Fold constants, then simplify algebraic identities & strength reductions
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

bool LocalOptimizer::optimizeBlock(BasicBlock* block) {
    if (block == nullptr) return false;
    bool anyChanged = false;
    int iter = 0;
    while (iter < 16) {
        ++iter;
        if (runSingleBlockSweep(block)) {
            anyChanged = true;
        } else {
            break;
        }
    }
    return anyChanged;
}

bool LocalOptimizer::optimizeCFG(CFG* cfg) {
    if (cfg == nullptr) return false;
    bool anyChanged = false;
    const NodeList<BasicBlock*>& blocks = cfg->blocks();
    for (size_t b = 0; b < blocks.size(); ++b) {
        if (optimizeBlock(blocks[b])) {
            anyChanged = true;
        }
    }
    return anyChanged;
}

} // namespace citu

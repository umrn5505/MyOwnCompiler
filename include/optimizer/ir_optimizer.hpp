#ifndef CITU_IR_OPTIMIZER_HPP
#define CITU_IR_OPTIMIZER_HPP

#include "../common/node_list.hpp"
#include "../ir/basic_block.hpp"
#include "../ir/cfg.hpp"
#include "../ir/tac.hpp"
#include <string>

namespace citu {

// ============================================================================
// OptStats — Tracks counts of every optimization transformation applied
// ============================================================================
struct OptStats {
    int constantsFolded;
    int algebraicSimplifications;
    int constantsPropagated;
    int copiesPropagated;
    int passesRun;

    OptStats()
        : constantsFolded(0),
          algebraicSimplifications(0),
          constantsPropagated(0),
          copiesPropagated(0),
          passesRun(0) {}

    int totalLocalChanges() const {
        return constantsFolded + algebraicSimplifications +
               constantsPropagated + copiesPropagated;
    }

    std::string summary() const;
};

// ============================================================================
// OptBinding & OptBindingTable — Custom per-block key->value binding table
// Tracks active local constant and copy bindings inside a single BasicBlock
// without using std::unordered_map.
// ============================================================================
struct OptBinding {
    std::string key;
    std::string value;
    bool        isConstant;

    OptBinding() : key(""), value(""), isConstant(false) {}
    OptBinding(const std::string& k, const std::string& v, bool isConst)
        : key(k), value(v), isConstant(isConst) {}
};

class OptBindingTable {
private:
    NodeList<OptBinding> entries_;

public:
    OptBindingTable() : entries_() {}

    void clear() { entries_.clear(); }

    // Insert or update key -> (value, isConstant)
    void set(const std::string& key, const std::string& value, bool isConstant);

    // Lookup key; returns nullptr if not present
    const OptBinding* find(const std::string& key) const;

    // Remove any entry whose key == name OR whose value == name
    void invalidate(const std::string& name);
};

// ============================================================================
// IROptimizer — Machine-Independent Optimizer on Direct CFG + TAC
// Local Basic-Block Passes:
//   1. Constant Folding (int, float, bool arithmetic, unary & relational ops)
//   2. Algebraic Simplification (x+0, x-0, x*1, x/1, x*0, x-x)
//   3. Local Constant & Copy Propagation (with reassignment invalidation)
// ============================================================================
class IROptimizer {
private:
    OptStats stats_;

    // Literal classification & formatting helpers
    static bool isIntLiteral(const std::string& s, long long& outVal);
    static bool isFloatLiteral(const std::string& s, double& outVal);
    static bool isBoolLiteral(const std::string& s, bool& outVal);
    static bool isAnyLiteral(const std::string& s);
    static std::string formatFloat(double val);

    // Single-instruction transformations
    bool tryFoldQuadruple(Quadruple& q);
    bool tryAlgebraicSimplify(Quadruple& q);

    // Local basic-block pass (propagates, folds, and simplifies in one sweep)
    bool optimizeBasicBlockPass(BasicBlock* block);

    // Fixed-point local optimization for one function CFG
    void optimizeFunction(CFG* cfg);

public:
    IROptimizer() : stats_() {}

    // Run machine-independent optimizations in-place over all function CFGs
    void optimize(IRProgram& program);

    const OptStats& stats() const { return stats_; }
};

} // namespace citu

#endif // CITU_IR_OPTIMIZER_HPP

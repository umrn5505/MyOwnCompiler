#ifndef CITU_LOCAL_OPTIMIZER_HPP
#define CITU_LOCAL_OPTIMIZER_HPP

#include "../common/node_list.hpp"
#include "../ir/basic_block.hpp"
#include "../ir/cfg.hpp"
#include "../ir/tac.hpp"
#include <string>

namespace citu {

// ============================================================================
// LocalOptStats — Counters for Intra-Block Peephole Optimizations
// ============================================================================
struct LocalOptStats {
    int constantsFolded;
    int algebraicSimplifications;
    int strengthReductions;
    int constantsPropagated;
    int copiesPropagated;

    LocalOptStats()
        : constantsFolded(0),
          algebraicSimplifications(0),
          strengthReductions(0),
          constantsPropagated(0),
          copiesPropagated(0) {}

    int totalChanges() const {
        return constantsFolded + algebraicSimplifications +
               strengthReductions + constantsPropagated + copiesPropagated;
    }
};

// ============================================================================
// LocalBinding & LocalBindingTable — Custom Per-Block Value Map
// Built directly on NodeList<LocalBinding> (no std::unordered_map / vector).
// Tracks active constant and copy bindings strictly within one BasicBlock.
// ============================================================================
struct LocalBinding {
    std::string key;
    std::string value;
    bool        isConstant;

    LocalBinding() : key(""), value(""), isConstant(false) {}
    LocalBinding(const std::string& k, const std::string& v, bool isConst)
        : key(k), value(v), isConstant(isConst) {}
};

class LocalBindingTable {
private:
    NodeList<LocalBinding> entries_;

public:
    LocalBindingTable() : entries_() {}

    void clear() { entries_.clear(); }
    size_t size() const { return entries_.size(); }

    // Insert or update key -> (value, isConstant)
    void set(const std::string& key, const std::string& value, bool isConstant);

    // Lookup active binding for key; returns nullptr if unbound
    const LocalBinding* find(const std::string& key) const;

    // Remove every entry whose key == name OR whose value == name
    void invalidate(const std::string& name);
};

// ============================================================================
// LocalOptimizer — Intra-Block Peephole Optimizer (Sub-Phase 6.1)
// Operates strictly within each BasicBlock::instructions() in-place without
// consulting CFG edges:
//   1. Local Constant & Copy Propagation (with reassignment invalidation)
//   2. Constant Folding (int, float, bool unary/binary + div-by-zero guard)
//   3. Algebraic Simplification (x+0, x-0, x*1, x/1, x*0, x-x, x==true/false)
//   4. Peephole Strength Reduction (x * 2 / 2 * x -> x + x)
// ============================================================================
class LocalOptimizer {
private:
    LocalOptStats stats_;

    bool tryFoldQuadruple(Quadruple& q);
    bool tryAlgebraicSimplify(Quadruple& q);
    bool runSingleBlockSweep(BasicBlock* block);

public:
    LocalOptimizer() : stats_() {}

    // Shared literal classification & formatting utilities
    static bool isIntLiteral(const std::string& s, long long& outVal);
    static bool isFloatLiteral(const std::string& s, double& outVal);
    static bool isBoolLiteral(const std::string& s, bool& outVal);
    static bool isAnyLiteral(const std::string& s);
    static std::string formatFloat(double val);

    void resetStats() { stats_ = LocalOptStats(); }
    const LocalOptStats& stats() const { return stats_; }

    // Optimize a single BasicBlock in-place until intra-block fixed point.
    // Returns true if at least one instruction was mutated.
    bool optimizeBlock(BasicBlock* block);

    // Optimize every BasicBlock in a function CFG independently.
    // Returns true if any block changed.
    bool optimizeCFG(CFG* cfg);
};

} // namespace citu

#endif // CITU_LOCAL_OPTIMIZER_HPP

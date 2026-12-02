# Phase 6: Machine-Independent IR Optimizer Design

This document describes the architecture, custom data structures, optimization passes, and `.opt.ir` serialization format implemented in **Phase 6 (Machine-Independent IR Optimization)** of the Citu compiler.

---

## 1. Architecture: Direct CFG In-Place Optimization

Because Phase 5 constructs an explicit **Control Flow Graph (CFG)** of `BasicBlock`s with bidirectional `predecessors` and `successors` edges, the Phase 6 optimizer (`IROptimizer`) operates directly on `IRProgram` without reparsing labels or rebuilding basic blocks:

- **Input:** Unoptimized `IRProgram` produced by `IRGenerator` (already written to `<filename>.ir`).
- **Output:** Optimized `IRProgram` serialized to `<filename>.opt.ir` with a `# optimizations:` summary header.
- **Custom Data Structures:** Uses `OptBindingTable` built on `NodeList<OptBinding>` (`include/common/node_list.hpp`) and `NodeList<BasicBlock*>` for reachability traversal — zero STL container wrappers.

---

## 2. Optimization Passes (`include/optimizer/ir_optimizer.hpp`, `src/optimizer/ir_optimizer.cpp`)

`IROptimizer::optimizeFunction(CFG*)` runs a bounded fixed-point loop combining six machine-independent passes:

### 2.1 Constant Folding (`tryFoldQuadruple`)
Evaluates compile-time constant unary (`neg`, `not`) and binary (`+`, `-`, `*`, `/`, `%`, `<`, `<=`, `>`, `>=`, `==`, `!=`) quadruples across `int`, `float`, and `bool` literals, rewriting the instruction to a direct copy `result = <folded_value>`. Division and modulo by zero are explicitly guarded so runtime behavior is preserved.

### 2.2 Algebraic Simplification (`tryAlgebraicSimplify`)
Simplifies algebraic identities and annihilators:
- `x + 0`, `0 + x`, `x - 0` → `x`
- `x * 1`, `1 * x`, `x / 1` → `x`
- `x * 0`, `0 * x`, `x - x` → `0`

### 2.3 Local Constant & Copy Propagation (`optimizeBasicBlockPass`)
Maintains a per-block `OptBindingTable` mapping variables/temporaries to known constants or simple copies. Substitutes bound values into read operands (arithmetic, unary, `IF_*_GOTO`, `PARAM`, `RETURN`, `[]=` offset/value, `=[]` offset) and invalidates any binding whose key or copy source is reassigned.

Example: 2D array literal indexing (`grid[1][2] = 50` on `int grid[2][3]`) folds and propagates straight from:
```text
t0 = 1 * 3
t1 = t0 + 2
t2 = t1 * 4
grid[t2] = 50
```
directly into:
```text
grid[20] = 50
```

### 2.4 Constant Branch Folding (`foldConstantBranches`)
When a `BasicBlock` terminates with `IF_FALSE_GOTO` or `IF_TRUE_GOTO` on a compile-time boolean literal (`true` or `false`):
- If always taken, rewrites the terminator to an unconditional `GOTO <target>` and disconnects all dead fallthrough edges.
- If never taken, disconnects the dead target edge and rewrites the terminator to `GOTO <fallthrough>`.

### 2.5 Unreachable Basic Block Pruning (`CFG::pruneUnreachableBlocks`)
Runs a BFS reachability traversal starting from `B0 (ENTRY)` over `successors_`, cleanly disconnects edges (`BasicBlock::clearEdges()`), deletes unreachable `BasicBlock*` nodes, and preserves bidirectional `predecessors_` / `successors_` symmetry across all surviving blocks.

### 2.6 Dead Code Elimination (`eliminateDeadCode`)
Collects every operand read across the function's surviving CFG blocks and removes:
- Side-effect-free definitions to unused compiler temporaries (`t0`, `t1`, …), iterated to clean up chained dead temporaries.
- Redundant self-assignments (`x = x`).

Side-effecting instructions (`CALL`, `PARAM`, `RETURN`, `[]=`, `GOTO`, `IF_FALSE_GOTO`, `IF_TRUE_GOTO`) are strictly preserved.

---

## 3. CLI Usage & `.opt.ir` Format

```bash
# Run the full Phase 1-6 pipeline (emits .prep through .opt.ir)
./citu examples/02_matrix_sensor_stats.citu --emit-all

# Emit and print only the optimized CFG + TAC IR
./citu examples/02_matrix_sensor_stats.citu --emit-opt-ir --print-opt-ir
```

All three golden sample programs (`01_grade_calculator.citu`, `02_matrix_sensor_stats.citu`, `03_inventory_struct.citu`) compile and optimize with **0 errors and 0 warnings**, producing `.opt.ir` files ready for Phase 7 target code generation.

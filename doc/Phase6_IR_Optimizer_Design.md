# Phase 6: Machine-Independent IR Optimizer Design

This document describes the modular architecture, custom data structures, data-flow analyses, optimization passes, and `.opt.ir` serialization format implemented in **Phase 6 (Machine-Independent IR Optimization)** of the Citu compiler.

---

## 1. Architecture: Modular CFG Optimization Pipeline

Because Phase 5 constructs an explicit **Control Flow Graph (CFG)** of `BasicBlock`s with bidirectional `predecessors` and `successors` edges, Phase 6 operates directly on `IRProgram` in-place through four focused modules under `include/optimizer/` and `src/optimizer/`:

| Module | Files | Responsibility |
|---|---|---|
| **Local Optimizer** | `local_optimizer.hpp/.cpp` | Intra-block peephole optimization (`LocalBindingTable`): constant folding, local constant/copy propagation, algebraic simplification, and strength reduction (`x * 2` → `x + x`). |
| **Data-Flow Engine** | `data_flow.hpp/.cpp` | Custom 64-bit `BitVector`, backward CFG **Liveness Analysis** (`USE[B]`, `DEF[B]`, `IN[B]`, `OUT[B]`), **Dominator Analysis** (`DOM[B]`), and **Natural Loop Detection** (innermost-first). |
| **Global Optimizer** | `global_optimizer.hpp/.cpp` | CFG-wide transformations: constant branch folding, unreachable block pruning, liveness-driven backward **Dead Code Elimination**, and **Loop-Invariant Code Motion (LICM)** with `PREHEADER` insertion. |
| **Pass Manager** | `ir_optimizer.hpp/.cpp` | `IROptimizer` orchestrating local and global passes in a bounded fixed-point loop per function and aggregating `OptStats`. |

All optimizer data structures (`LocalBindingTable`, `BitVector`, `LivenessInfo`, `DominatorInfo`, `NaturalLoop`) are built directly on custom C++17 classes and `NodeList<T>` (`include/common/node_list.hpp`) with zero STL container wrappers.

---

## 2. Local Basic-Block Passes (`LocalOptimizer`)

`LocalOptimizer::optimizeBlock(BasicBlock*)` mutates `BasicBlock::instructions()` in-place until a local fixed point without consulting CFG edges:

1. **Local Constant & Copy Propagation:** Tracks active `(key -> value, isConstant)` bindings inside a single block via `LocalBindingTable`, substituting bound operands in arithmetic, unary, branches, `PARAM`, `RETURN`, `[]=`, and `=[]`. Any write to a variable invalidates every binding whose key **or** copy source matches that variable.
2. **Constant Folding:** Evaluates unary (`neg`, `not`) and binary (`+`, `-`, `*`, `/`, `%`, `<`, `<=`, `>`, `>=`, `==`, `!=`) operations on `int`, `float`, and `bool` literals, guarding against division/modulo by zero.
3. **Algebraic Simplification:** Collapses `x + 0`, `0 + x`, `x - 0`, `x * 1`, `1 * x`, `x / 1`, `x == true` → `x`; `x * 0`, `0 * x`, `x - x` → `0`; `x == false` → `not x`.
4. **Peephole Strength Reduction:** Rewrites `x * 2` / `2 * x` → `x + x`.

Example: 2D array literal indexing (`grid[1][2] = 50` on `int grid[2][3]`) folds directly into `grid[20] = 50`.

---

## 3. Data-Flow Analysis & Global Passes (`DataFlowAnalyzer` & `GlobalOptimizer`)

### 3.1 Backward Liveness Analysis (`DataFlowAnalyzer::analyzeLiveness`)
Computes bit-packed `USE[B]`, `DEF[B]`, `IN[B]`, and `OUT[B]` sets via fixed-point iteration:

$$\text{OUT}[B] = \bigcup_{S \in \text{succ}(B)} \text{IN}[S], \qquad \text{IN}[B] = \text{USE}[B] \cup (\text{OUT}[B] \setminus \text{DEF}[B])$$

Persistent `static` locals recorded on `CFG::persistentVars()` are seeded into `OUT[EXIT]` so updates like `static int validCount` in `02_matrix_sensor_stats.citu` remain live at function exit.

### 3.2 Liveness-Driven Dead Code Elimination (`GlobalOptimizer::eliminateDeadCode`)
Walks each `BasicBlock` backward starting from `live = OUT[B]`. Any side-effect-free instruction whose defined variable or temporary is not live (or any self-copy `x = x`) is deleted, while side-effecting instructions (`CALL`, `PARAM`, `RETURN`, `[]=`, jumps) are strictly preserved.

### 3.3 Constant Branch Folding & Unreachable Block Pruning
- Rewrites `IF_FALSE_GOTO` / `IF_TRUE_GOTO` on compile-time boolean literals into unconditional `GOTO` and disconnects dead CFG edges.
- `CFG::pruneUnreachableBlocks()` runs BFS from `B0 (ENTRY)` to delete unreachable blocks while preserving symmetric `predecessors_` / `successors_` links.

### 3.4 Dominators, Natural Loops & Loop-Invariant Code Motion (LICM)
- `DataFlowAnalyzer::computeDominators()` computes `DOM[B]` using `BitVector::intersectWith()`.
- `DataFlowAnalyzer::findNaturalLoops()` identifies back-edges `latch -> header` (`header in DOM[latch]`), extracts loop bodies via reverse-BFS, and sorts loops innermost-first.
- `GlobalOptimizer::hoistLoopInvariants()` hoists pure, trap-free (`+`, `-`, `*`, `neg`, `not`, `=`, comparisons; excluding `/`, `%`, `CALL`, memory accesses) loop-invariant instructions into dedicated `(PREHEADER)` blocks created via `CFG::insertPreHeader()`, verifying single-definition, dominance, and loop-exit liveness safety.

In `examples/02_matrix_sensor_stats.opt.ir`, LICM automatically hoists `r * 3` and `row * 3` out of all three inner column loops into explicit `(PREHEADER)` blocks:

```text
  BLOCK B34 (PREHEADER):
    Preds: [B2] | Succs: [B5]
    t4 = r * 3
    GOTO B5
  BLOCK B35 (PREHEADER):
    Preds: [B27] | Succs: [B29]
    t27 = row * 3
    GOTO B29
  BLOCK B36 (PREHEADER):
    Preds: [B10] | Succs: [B13]
    t11 = r * 3
    GOTO B13
```

---

## 4. CLI Usage & `.opt.ir` Output

```bash
# Run the full Phase 1-6 pipeline (emits .prep through .opt.ir)
./citu examples/02_matrix_sensor_stats.citu --emit-all

# Emit and print only the optimized CFG + TAC IR
./citu examples/02_matrix_sensor_stats.citu --emit-opt-ir --print-opt-ir
```

All three golden sample programs (`01_grade_calculator.citu`, `02_matrix_sensor_stats.citu`, `03_inventory_struct.citu`) compile and optimize with **0 errors and 0 warnings**, producing verified `.opt.ir` artifacts ready for Phase 7 target code generation.

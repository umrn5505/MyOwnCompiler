# Phase 5: Intermediate Code Generation & Direct CFG Design

This document describes the architecture, custom data structures, lowering rules, and `.ir` serialization format implemented in **Phase 5 (Intermediate Code Generation)** of the Citu compiler.

---

## 1. Architectural Decision: Direct CFG Generation

Rather than generating a flat linear instruction list and slicing it into basic blocks in a later pass, the Citu IR Generator constructs an explicit **Control Flow Graph (CFG)** of interconnected **Basic Blocks** directly during AST traversal:

- **Input:** Type-checked, symbol-bound AST produced by Phase 4 (`SemanticAnalyzer`) plus the scoped `SymbolTable` (which supplies array dimensions, element sizes, and struct field byte offsets).
- **Output:** An `IRProgram` containing one `CFG` per defined function, serialized to `<filename>.ir`.
- **Phase 6 Readiness:** Every `BasicBlock` tracks bidirectional `predecessors` and `successors` edges, allowing Phase 6 machine-independent optimization passes (constant folding, dead code elimination, copy propagation, loop-invariant code motion) to operate directly on the CFG without parsing labels back into a graph.

---

## 2. Custom Data Structures (`include/ir/`)

All IR containers are implemented using custom C++17 classes built on `NodeList<T>` (`include/common/node_list.hpp`) with RAII ownership and deleted copy constructors where appropriate:

| Header | Type | Responsibility |
|---|---|---|
| `include/ir/tac.hpp` | `Quadruple` | Four-field Three-Address Code instruction `(op, arg1, arg2, result)` with `toTACString()` formatter. |
| `include/ir/basic_block.hpp` | `BasicBlock` | Labeled block (`B0`, `B1`, …) storing `NodeList<Quadruple>`, bidirectional `predecessors_` / `successors_` with duplicate-edge protection, and `isTerminated()` detection (`GOTO`, `RETURN`). |
| `include/ir/cfg.hpp` | `CFG`, `IRProgram` | Function-level CFG owning all `BasicBlock*` nodes (entry `B0`, lazy terminal `exitBlock`), edge wiring (`connect()`), and program-level `.ir` formatting (`formatIR()`, `writeIRFile()`). |
| `include/ir/ir_generator.hpp` & `src/ir/ir_generator.cpp` | `IRGenerator` | `ASTVisitor` implementation maintaining `currentCFG_`, `currentBlock_`, per-function temporary counter (`t0`, `t1`, …), and `break`/`continue` target stacks. |

---

## 3. Expression Flattening & Temporaries

- Temporaries are allocated sequentially per function via `newTemp()` (`t0`, `t1`, `t2`, …) and reset at the start of every function definition.
- Arithmetic, relational, and unary expressions flatten bottom-up into quadruples appended to `currentBlock_`:
  ```text
  t0 = b * c
  t1 = a + t0
  t2 = - d
  t3 = t1 - t2
  res = t3
  ```
- Compound assignments (`+=`, `-=`) and increment/decrement (`++`, `--`) expand into load-compute-store TAC sequences that work uniformly for scalar variables, array elements, and struct fields.

---

## 4. Control Flow Graph Wiring & Short-Circuit Logic

- **`if` / `else if` / `else`:** Creates `thenBlock`, optional `elseBlock`, and `mergeBlock`. Emits `IF_FALSE <cond> GOTO <falseTarget>`, wires both outgoing edges from the condition block, and appends `GOTO <mergeBlock>` at the end of every non-terminated branch.
- **`while` loops:** Creates `condBlock`, `bodyBlock`, and `exitBlock`. Wires `entry -> condBlock`, `condBlock -> {bodyBlock, exitBlock}`, and a back-edge `bodyBlock -> condBlock` (`GOTO condBlock`).
- **`for` loops:** Creates `condBlock`, `bodyBlock`, `updateBlock`, and `exitBlock`. Normal body completion and `continue` statements target `updateBlock`, which loops back to `condBlock`; `break` statements target `exitBlock`.
- **`switch` statements:** Enforces Citu's non-falling-through `switch` semantics by wiring every `case` and `default` block directly to `exitBlock` via `GOTO exitBlock`.
- **Short-Circuit `and` / `or`:** Avoids evaluating the right-hand operand when the left-hand operand determines the boolean result:
  - `lhs and rhs`: `IF_FALSE lhs GOTO falseBlock` bypasses `rhs` and assigns `t = false`.
  - `lhs or rhs`: `IF_TRUE lhs GOTO trueBlock` bypasses `rhs` and assigns `t = true`.

---

## 5. Memory Lowering, Functions & Built-In I/O

### 5.1 Multidimensional Array Lowering
Citu multidimensional array accesses (e.g., `grid[r][c]` on `int grid[2][3]`) are lowered directly into row-major flat byte-offset arithmetic using dimensions and element sizes recorded in the Phase 4 `SymbolTable`:

```text
t4 = r * 3
t5 = t4 + c
t6 = t5 * 4
grid[t6] = t3      # indexed store ('[]=')
t14 = grid[t13]    # indexed load  ('=[]')
```

### 5.2 Struct Member Offset Lowering
Struct field accesses (e.g., `laptop.price`, `laptop.quantity -= userQty`) resolve their cumulative byte offset from the struct's `memberScope` in the `SymbolTable` and emit direct offset-indexed loads/stores:

```text
laptop[0] = 101
laptop[4] = 85000.0
laptop[8] = 4
laptop[12] = true
```

### 5.3 Functions, Returns & Built-In I/O
- **Calls (`FuncCallNode`):** Evaluates all arguments first, emits `PARAM <arg>` for each argument, and then emits `t = CALL name, argc` (for non-`void` calls) or `CALL name, argc` (for `void` calls).
- **Returns (`ReturnStmtNode`):** Emits `RETURN <val>` (or `RETURN`) and wires `currentBlock_` to the function's dedicated `exitBlock`. `void` functions that fall off the end of their body receive an implicit `RETURN` wired to `exitBlock`.
- **Built-in I/O (`IOStmtNode`):**
  - `print(...)` lowers each argument to a typed runtime call (`__citu_print_int`, `__citu_print_float`, `__citu_print_char`, `__citu_print_bool`, `__citu_print_string`) followed by `CALL __citu_print_endl, 0`.
  - `input(lvalue)` lowers to a typed runtime read (`__citu_input_int`, `__citu_input_float`, `__citu_input_char`, `__citu_input_bool`, `__citu_input_string`) stored directly into the target scalar, array element, or struct field.

---

## 6. `.ir` Output Format & CLI Integration

The CLI driver (`src/main.cpp`) exposes Phase 5 via `--emit-ir`, `--print-ir`, and `--emit-all`:

```bash
./citu examples/02_matrix_sensor_stats.citu --emit-ir --print-ir
./citu examples/03_inventory_struct.citu --emit-all
```

Example `.ir` excerpt:

```text
FUNCTION calculateTotal(unitPrice, qty) -> float:
  BLOCK B0 (ENTRY):
    Preds: [] | Succs: [B1]
    t0 = unitPrice * qty
    subtotal = t0
    t1 = subtotal * 0.17
    tax = t1
    t2 = subtotal + tax
    RETURN t2
  BLOCK B1 (EXIT):
    Preds: [B0] | Succs: []
    (empty)
```

All three golden sample programs (`01_grade_calculator.citu`, `02_matrix_sensor_stats.citu`, `03_inventory_struct.citu`) compile through Phase 5 with **0 errors and 0 warnings**, producing complete `.prep`, `.tokens`, `.parsetree`, `.ast`, `.symtab`, and `.ir` artifacts.

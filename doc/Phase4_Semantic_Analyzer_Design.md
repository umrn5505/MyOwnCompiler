# Citu Compiler — Phase 4 Semantic Analyzer & Scoped Symbol Table Design

> **Navigation:** [Master Spec](Citu_Compiler_Specification.md) · [Code Examples](Code_Examples.md) · [Language Grammar](Language_Grammar.md) · [Language & Compiler Specification](Language_Specification.md) · [Phase 3 Parser & AST Design](Phase3_Parser_and_AST_Design.md) · **Phase 4 Semantic Analyzer Design**

| Field | Details |
| :--- | :--- |
| **Phase** | Phase 4: Semantic Analyzer & Scoped Symbol Table (Sub-Phases 4.1 – 4.4) |
| **Compiler Standard & Flags** | `g++ -std=c++17 -Wall -Wextra -Werror -Wpedantic` |
| **Sanitizers Verified** | `-fsanitize=address,undefined -fno-omit-frame-pointer` |
| **Intermediate Output** | `<stem>.symtab` (Scoped Symbol Table & Frame Size Summary) |

---

## 1. Modular Directory Layout (`include/semantic/` & `src/semantic/`)

Phase 4 plugs directly into the Phase 3 `ASTVisitor` interface and forward-pass AST metadata slots (`resolvedType`, `scopeId`, `isConstantExpr`, `symbol`) without refactoring earlier phases:

```text
MyOwnCompiler/
├── include/
│   ├── common/
│   │   ├── error_reporter.hpp          # reportSemanticError() & reportSemanticWarning()
│   │   ├── token.hpp
│   │   └── node_list.hpp
│   ├── lexer/
│   ├── parser/
│   └── semantic/
│       ├── symbol_table.hpp            # SymbolCategory, SymbolEntry, custom ScopeTable & SymbolTable
│       └── semantic_analyzer.hpp       # SemanticAnalyzer : public ASTVisitor
└── src/
    ├── lexer/
    ├── parser/
    ├── semantic/
    │   ├── symbol_table.cpp            # Custom FNV-1a hash scopes, parent chain lookup & .symtab emitter
    │   └── semantic_analyzer.cpp       # Full semantic pass across Sub-Phases 4.1 - 4.4
    └── main.cpp                        # Updated CLI driver (--emit-symtab, --print-symtab, --emit-all)
```

---

## 2. Custom Scoped Symbol Table Architecture (Sub-Phase 4.1)

- **`citu::SymbolEntry`:** Stores `name`, `category` (`variable`, `array`, `param`, `function`, `struct`, `member`), `dataType` (or function signature such as `int(int,int)`), `NodeList<int> dimensions`, `isConst`, `isStatic`, `file`, `declarationLine`, `declarationCol`, `memoryOffset`, `storageLabel` (e.g., `.data:acceptReading.validCount` for `static` locals), `byteSize`, `scopeId`, `paramTypes`, `memberScope`, and `isReferenced`.
- **`citu::ScopeTable`:** A tree node using a custom 32-bucket **FNV-1a separate-chaining hash map** (`BucketNode* buckets_[32]`), linked upward via `parentScope_` and downward via `NodeList<ScopeTable*> childScopes_`. Preserves declaration order via `insertionOrder_` for deterministic `.symtab` formatting.
- **`citu::SymbolTable`:** Manages Scope `0` (`global`) and all nested `{ ... }` scopes in creation order (`allScopes_`), retaining every scope after `exitScope()` so `.symtab` dumping and Phase 5 IR Generation can inspect the full scope tree.
  - **Function Scopes:** Parameters share a scope with the function body, and local stack frame byte offsets are allocated across all nested blocks inside that function.
  - **`for` Loop Scopes:** Loop header declarations (`for (int r = 0; ...)`) share a scope with the loop body so sibling loops can cleanly reuse loop counter names.
  - **Struct Member Scopes:** Each `struct` gets a dedicated `memberScope` computing exact byte offsets and total struct byte size.

---

## 3. Semantic Rules Enforced (Sub-Phases 4.2 – 4.4)

### 3.1 Type Resolution, Expressions & `auto` Inference (Sub-Phase 4.2)
- Resolves primitive types (`int`, `float`, `char`, `bool`, `string`) across `LiteralNode`, `IdentifierExprNode`, `UnaryExprNode`, `BinaryExprNode`, and `FuncCallNode`.
- **Implicit Numeric Widening:** Allows `char -> int` and `int / char -> float` (e.g., `sum * 1.0 / count` widens cleanly to `float`), while rejecting lossy narrowing (`float -> int`) and incompatible assignments (`int = "text"`, `bool = 42`).
- **Strict Modulo:** Enforces `int` operands on `%` (rejects `float % int`).
- **`auto` Inference:** Evaluates the RHS initializer first, rejects `void` initializers (`auto x = printDivider();`), and locks the deduced type and byte size into both `VarDeclNode::resolvedType` and `SymbolEntry::dataType`.
- **Undeclared & Redeclared Identifiers:** Rejects any undeclared identifier on LHS or RHS and rejects duplicate declarations in the exact same scope while permitting inner-scope shadowing.
- **Function Calls:** Validates callee existence, argument count, and per-argument assignment compatibility.

### 3.2 Multidimensional Arrays, Structs & `const` Enforcement (Sub-Phase 4.3)
- **`const` Immutability:** Ensures `const` declarations are initialized immediately and rejects any mutation of `const` variables or `const` parameters via `=`, `+=`, `-=`, `++`, `--`, or `input()`.
- **Multidimensional Arrays:** Validates both `ArrayAccessExprNode` (RHS) and `LValueNode` (LHS / `input()`):
  - Rejects subscripting scalar variables (`scalar[0]`).
  - Enforces exact dimension bracket count (`grid[2][3]` requires 2 index brackets).
  - Enforces strictly `int` index expressions.
  - Performs **compile-time bounds checking** on constant integer indices (`0 <= idx < dim`).
  - Rejects using a bare array name without subscript indexing.
- **Structs & Dot-Operator Access:**
  - Rejects duplicate struct fields and direct self-containment by value (`struct Node { Node next; };`).
  - Validates dot-operator chains (`laptop.price`, `laptop.tag.amount`) against the struct's `memberScope`, rejecting nonexistent fields, dot-access on primitive types, and `input()` directly into a whole struct.

### 3.3 Control Flow Validation & `.symtab` Emitter (Sub-Phase 4.4)
- **Boolean Conditions:** Conditions in `if`, `else if`, `while`, and `for` must evaluate strictly to `bool`.
- **Return Validation:** Enforces that `void` functions never return a value, non-`void` functions return a compatible value, and every execution path of a non-`void` function guarantees a return.
- **Jump Context:** `break` is only allowed inside loops (`for`, `while`) or `switch`; `continue` is only allowed inside loops.
- **Switch / Case Validation:** `switch` expressions must be `int` or `char`; `case` labels must match the `switch` expression type with no duplicates.
- **Static & Entry Point Checks:** Verifies `static` variable initializers are compile-time constants, verifies the program defines entry point `int main()`, and emits non-fatal warnings for unused local `const` declarations.
- **`.symtab` Output:** Emits an aligned table (`ScopeID | Parent | Name | Category | Type | Dimensions | Const | Static | Line | Offset`) with per-function stack frame sizes and error/warning summaries.

---

## 4. CLI Usage & Verification Summary

```bash
# Build the compiler
make build

# Run full Phase 1-4 pipeline (.prep, .tokens, .parsetree, .ast, .symtab)
./citu examples/01_grade_calculator.citu --emit-all

# Emit or print only the scoped symbol table
./citu examples/02_matrix_sensor_stats.citu --emit-symtab --print-symtab

# Run all golden example programs
make examples
```

All three Phase 1 golden sample programs (`01_grade_calculator.citu`, `02_matrix_sensor_stats.citu`, `03_inventory_struct.citu`) pass semantic analysis with **0 errors**, generating complete `.prep`, `.tokens`, `.parsetree`, `.ast`, and `.symtab` files.

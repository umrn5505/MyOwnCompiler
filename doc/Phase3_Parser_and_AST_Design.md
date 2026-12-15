# Citu Compiler — Phase 3 Syntax Analyzer, Parse Tree & AST Design

> **Navigation:** [Master Spec](Citu_Compiler_Specification.md) · [Code Examples](Code_Examples.md) · [Language Grammar](Language_Grammar.md) · [Language & Compiler Specification](Language_Specification.md) · [Phase 2 Preprocessor & Lexer Design](Phase2_Preprocessor_and_Lexer_Design.md) · **Phase 3 Parser & AST Design** · [Phase 4 Semantic Analyzer Design](Phase4_Semantic_Analyzer_Design.md)

| Field | Details |
| :--- | :--- |
| **Phase** | Phase 3: Syntax Analyzer (Recursive Descent Parser), Parse Tree & AST |
| **Compiler Standard & Flags** | `g++ -std=c++17 -Wall -Wextra -Werror -Wpedantic` |
| **Sanitizers Verified** | `-fsanitize=address,undefined -fno-omit-frame-pointer` |
| **Intermediate Outputs** | `<stem>.parsetree` (Concrete Parse Tree), `<stem>.ast` (Abstract Syntax Tree) |

---

## 1. Modular Directory Layout (`common/`, `lexer/`, `parser/`)

In Phase 3, `include/` and `src/` were reorganized into modular subdirectories so upcoming phases (`semantic/`, `ir/`, `optimizer/`, `codegen/`, `linker/`) plug in without cluttering a flat directory:

```text
MyOwnCompiler/
├── include/
│   ├── common/
│   │   ├── error_reporter.hpp     # CompilerError & custom linked ErrorList
│   │   ├── token.hpp              # TokenType, Token, custom KeywordMap & TokenStream
│   │   └── node_list.hpp          # Custom templated dynamic array NodeList<T>
│   ├── lexer/
│   │   ├── preprocessor.hpp       # Preprocessor & custom MacroTable
│   │   └── lexer.hpp              # Lexer (DFA scanner) & .tokens table emitter
│   └── parser/
│       ├── parse_tree.hpp         # Concrete ParseTreeNode & .parsetree serializer
│       ├── ast.hpp                # Polymorphic ASTNode hierarchy & ASTVisitor interface
│       └── parser.hpp             # Recursive Descent Parser & ParseResult container
└── src/
    ├── lexer/
    │   ├── preprocessor.cpp
    │   └── lexer.cpp
    ├── parser/
    │   ├── parse_tree.cpp
    │   ├── ast.cpp
    │   └── parser.cpp
    └── main.cpp                   # Unified CLI driver (--emit-prep, --emit-tokens, --emit-parsetree, --emit-ast, --emit-all)
```

---

## 2. Custom C++ Data Structures & Forward-Pass AST Design

### 2.1 Custom Dynamic Array (`citu::NodeList<T>` in `include/common/node_list.hpp`)
- Manages a raw `T* data_` buffer with capacity doubling (`0 -> 4 -> 8 -> 16 ...`), deep copy, move semantics, and a recursive pointer-deletion helper `deleteAllNodes(NodeList<Ptr*>&)`.
- Used across both `ParseTreeNode` and `ASTNode` subclasses to store child nodes, function parameters, array dimensions (`NodeList<int>`), and multidimensional array index expressions (`NodeList<ExprNode*>`).

### 2.2 Concrete Parse Tree (`citu::ParseTreeNode` in `include/parser/parse_tree.hpp`)
- Captures every grammar derivation rule (`Program`, `DeclList`, `TopLevelDecl`, `FunctionDecl`, `Block`, `StmtList`, `Statement`, `SimpleStmt`, `VarDeclStmt`, `Expr -> OrExpr -> ... -> PrimaryExpr`) and every matched terminal token (`KW_INT "int"`, `SEMICOLON ";"`, `NEWLINE "\n"`).
- Serializes directly to `<filename>.parsetree` with 2-space indentation and `[line N]` annotations on top-level declarations and statements.

### 2.3 Polymorphic AST & Forward-Pass Metadata Slots (`citu::ASTNode` in `include/parser/ast.hpp`)
Every AST node inherits from `ASTNode`, which reserves metadata slots for Phases 4–7 and exposes a pure virtual `accept(ASTVisitor&)` hook:

```cpp
struct ASTNode {
    std::string file;
    int         line;
    int         column;

    // Reserved Forward-Pass Metadata Slots (Phases 4, 5, 6, 7)
    std::string  resolvedType;   // Phase 4 Semantic Analyzer: evaluated type ("int", "float", "Item")
    int          scopeId;        // Phase 4 Scoped Symbol Table: enclosing scope ID (-1 until bound)
    bool         isConstantExpr; // Phase 6 Optimizer: true if evaluable at compile time
    std::string  constValText;   // Phase 6 Optimizer: folded constant literal representation
    SymbolEntry* symbol;         // Phase 4/5: pointer to resolved SymbolEntry in SymbolTable

    virtual ~ASTNode() = default;
    virtual void accept(ASTVisitor& visitor) = 0;
};
```

- **Visitor Pattern (`citu::ASTVisitor`):** Allows Phase 3's `ASTPrintVisitor`, Phase 4's Type Checker & Symbol Table Builder, Phase 5's Three-Address Code IR Generator, and Phase 6's Constant Folder to traverse and annotate the AST cleanly without modifying the AST node classes.

---

## 3. Grammar Rules Enforced by the Recursive Descent Parser

1. **One Statement Per Line (`consumeStmtTerminator`):**
   - Every simple statement (`VarDeclStmt`, `AssignStmt`, `FuncCallStmt`, `IOStmt`, `ReturnStmt`, `BreakStmt`, `ContinueStmt`) must end with `;` followed immediately by `TOKEN_NEWLINE` (or `TOKEN_EOF`).
   - Placing two statements on the same line (e.g., `int a = 1; int b = 2;`) reports a syntax error at the second statement's exact `line:col`.
2. **Single Variable Per Declaration (`parseVarDecl`):**
   - Rejects comma-separated declarations (`int a, b = 5;` or `int a = 1, b = 2;`) with `"multiple variable declarations on a single line are not allowed in Citu"`.
3. **Mandatory `{}` Block Scopes (`parseBlock`):**
   - Every `function`, `struct` (with trailing `;`), `if`, `else if`, `else`, `while`, `for`, `switch`, `case`, and `default` requires `{` followed by `TOKEN_NEWLINE` and a closing `}`. Unbraced single-line bodies (`if (a > 0) a = 1;`) are rejected.
4. **Same-Line Initialization for `const` and `auto`:**
   - `const int MAX = 100;` and `auto total = addBonus(m, b);` are valid; `auto x;` or `const int MAX;` is rejected at parse time.
5. **Multidimensional Arrays:**
   - Declarations parse arbitrary compile-time dimensions `ArrayDimsDecl -> ( "[" INT_LIT "]" )+` into `ArrayDeclNode::dims`.
   - Element accesses parse `ArrayDimsAccess -> ( "[" Expr "]" )+` into `LValueNode::indices` (on the LHS of assignments/`input`) or `ArrayAccessExprNode::indices` (inside expressions).
6. **Non-Associative Comparisons & Excluded C++ Keywords:**
   - Chained comparisons (`a < b < c` or `a == b == c`) and excluded C++ keywords (`class`, `do`, inline `++`/`--` inside expressions) are rejected with clear error messages.
7. **Panic-Mode Error Recovery (`synchronizeToNextLine`):**
   - On a syntax error, the parser logs the diagnostic into `ErrorList`, advances to the next `TOKEN_NEWLINE` or closing `}` (always advancing at least one token to prevent infinite loops), and continues parsing the rest of the file.

---

## 4. CLI Usage for Phase 3

```bash
# Build the Citu compiler
make build

# Emit .prep, .tokens, .parsetree, and .ast for a Citu program
./citu examples/01_grade_calculator.citu --emit-all

# Or emit specific intermediate files
./citu examples/02_matrix_sensor_stats.citu --emit-parsetree --emit-ast
```

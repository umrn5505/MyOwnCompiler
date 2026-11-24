# Citu Language & Compiler Specification (Roadmap, Data Structures & File Formats)

> **Navigation:** [Master Spec](Citu_Compiler_Specification.md) · [Code Examples](Code_Examples.md) · [Language Grammar](Language_Grammar.md) · **Language & Compiler Specification** · [Phase 3 Parser & AST Design](Phase3_Parser_and_AST_Design.md) · [Phase 4 Semantic Analyzer Design](Phase4_Semantic_Analyzer_Design.md)

This document covers the **8-Phase Compiler Roadmap** (Section 1), the **Planned C++ Data Structures** (Section 2 / Requirement 3), and the **Intermediate File Formats** (Section 3 / Requirement 4).

---

## 1. Project Roadmap

The compiler is built as a pipeline. Each stage reads the previous stage's output and writes its own intermediate file, so we can test and debug each phase on its own before moving on.

```mermaid
flowchart LR
    SRC["program.citu"] --> PP["Preprocessor"]
    PP -->|program.prep| LEX["Lexer"]
    LEX -->|program.tokens| PAR["Parser"]
    PAR -->|"program.parsetree / program.ast"| SEM["Semantic Analyzer"]
    SEM -->|program.symtab| IRG["IR Generator"]
    IRG -->|program.ir| OPT["IR Optimizer"]
    OPT -->|program.opt.ir| CG["HW Optimizer + Code Gen"]
    CG -->|"program.opt.s / program.o"| LNK["Linker"]
    LIB["libcitu.a (runtime)"] --> LNK
    LNK --> EXE["program.exe"]
```

| Phase | Component | Reads | Writes |
|---|---|---|---|
| 1 | Specification & design | – | `doc/Citu_Compiler_Specification.md` (+ modular docs in `doc/`) |
| 2 | Preprocessor + Lexical Analyzer | `program.citu` | `program.prep`, `program.tokens` |
| 3 | Syntax Analyzer (Parser) | `program.tokens` | `program.parsetree`, `program.ast` |
| 4 | Semantic Analyzer + Symbol Table | `program.ast` | `program.symtab` (plus a type-annotated AST in memory) |
| 5 | Intermediate Code Generator | annotated AST + symbol table | `program.ir` |
| 6 | Machine-Independent Optimizer | `program.ir` | `program.opt.ir` |
| 7 | Hardware Optimizer + Target Code Generator | `program.opt.ir` | `program.opt.s`, `program.o` |
| 8 | Linker | `program.o` + `libcitu.a` | `program.exe` |

### Phase 1 (Current Phase): Specification & Design
- Define the Citu language: keywords, types, operators, and the strict line rules.
- Write the lexical grammar (token regular expressions) and the syntax grammar (EBNF).
- Plan the custom C++ data structures each phase will use.
- Define the format of every intermediate file.
- Write 3 sample Citu programs that use the main features.

### Phase 2: Preprocessor & Lexical Analyzer
- **Preprocessor:** handle `#include "file.citu"` (textual include, each file included only once), expand `#define NAME value` macros, strip `//` and `/* */` comments, and write `#line` markers so later errors still point at the right file and line.
- **Lexer:** turn the preprocessed text into tokens using longest-match scanning, look up keywords in a hash map, track line and column for every token, and emit `NEWLINE` tokens because Citu's grammar depends on line endings.

### Phase 3: Syntax Analyzer (Parser)
- Hand-written recursive-descent parser (LL(1), with LL(2) at a couple of decision points, see [Language Grammar — Part B](Language_Grammar.md#part-b-syntax-rules--context-free-grammar-ebnf)).
- Build the full **Parse Tree** (for the `.parsetree` dump) and the condensed **AST** used by later phases.
- Enforce the syntax-level rules: one statement per line (`;` followed by `NEWLINE`), single-variable declarations, and mandatory `{}` on every block.

### Phase 4: Semantic Analyzer & Symbol Table
- Build the scoped symbol table (one scope per `{}` block, linked to its parent).
- Type checking for expressions, assignments, conditions, function calls, and `return`.
- `auto` type inference from the initializer, and `const` checks (no assignment, `++`/`--`, or `input()` on a constant).
- Multidimensional array checks: the index count must match the declared dimensions, indices must be `int`, and constant indices are checked against the bounds at compile time.
- `break`/`continue` placement checks, `struct` member checks, and the `main` entry-point check.

### Phase 5: Intermediate Code Generator
- Walk the annotated AST and produce **Three-Address Code** stored as **quadruples**.
- Lower multidimensional array accesses into flat **row-major** byte offsets (for example, `a[i][j]` in `int a[R][C]` becomes `(i*C + j) * 4`).
- Lower control flow (`if`, loops, `switch`, `break`, `continue`) into labels and conditional jumps, and lower `print`/`input` into calls to runtime functions.

### Phase 6: Machine-Independent Optimization
- Split the IR into basic blocks and build a **Control Flow Graph**.
- Passes: **Constant Folding**, **Constant Propagation**, **Dead Code Elimination**, and **Loop-Invariant Code Motion** (LICM).

### Phase 7: Hardware-Based Optimization & Target Code Generation
- **Register allocation** using live ranges and an interference graph (graph colouring onto `R0`–`R12`).
- **Instruction scheduling** inside basic blocks to hide load latency.
- **Peephole optimization** on the generated assembly (remove redundant loads/stores and moves, use cheaper instruction forms).
- **Cache-friendly loops** for multidimensional arrays: keep row-major traversal order (inner loop on the last index) and turn repeated index math into a pointer that is just incremented.
- Emit the assembly file (`.opt.s`) and the relocatable object file (`.o`).

### Phase 8: Linker
- Combine `program.o` with the Citu runtime library `libcitu.a`.
- Resolve external symbols: built-in `print`/`input` runtime routines, functions declared in `#include`d modules (like `io.citu`), and the `_start` entry code.
- Apply relocations and write the final executable `program.exe`.

---

## 2. Planned Data Structures (Requirement 3)

This section lists the main C++ data structures we plan to build for each phase. The code blocks are **conceptual outlines** to show the design (field names, containers, and links). They are not the final source files. In the real code we may use `std::unique_ptr` instead of raw pointers for tree ownership, but the shape stays the same.

| Phase | Structure | Main containers |
|---|---|---|
| Preprocessor | Macro table, include set | `std::unordered_map<std::string, std::string>`, `std::unordered_set<std::string>` |
| Lexer | Keyword dictionary, token list | `std::unordered_map<std::string, TokenType>`, `std::vector<Token>` |
| Parser | Parse tree, AST | n-ary trees (`std::vector<Node*> children`) |
| Semantic | Scoped symbol table | tree of `std::unordered_map<std::string, SymbolEntry>` linked by `parentScope` |
| IR + optimizer | Quadruple list, basic blocks, CFG | `std::vector<Quadruple>`, graph of `BasicBlock` nodes |
| Hardware optimizer | Interference graph, register/address descriptors | adjacency map, `std::array`, `std::unordered_map` |

### 2.1 Keyword Dictionary & Token List (Lexer)

Every token category gets an enum value. Keywords are stored in a hash map so that, after the lexer scans an identifier-shaped word, it can check in O(1) on average whether the word is a keyword.

```cpp
enum class TokenType {
    // keywords
    KW_INT, KW_FLOAT, KW_CHAR, KW_BOOL, KW_STRING, KW_VOID,
    KW_CONST, KW_STATIC, KW_AUTO,
    KW_IF, KW_ELSE, KW_SWITCH, KW_CASE, KW_DEFAULT,
    KW_FOR, KW_WHILE, KW_BREAK, KW_CONTINUE, KW_RETURN,
    KW_STRUCT, KW_PRINT, KW_INPUT,
    // literals and names
    IDENTIFIER, INT_LIT, FLOAT_LIT, CHAR_LIT, STRING_LIT, BOOL_LIT,
    // operators
    PLUS, MINUS, STAR, SLASH, PERCENT, INC, DEC,
    ASSIGN, PLUS_ASSIGN, MINUS_ASSIGN,
    EQ, NEQ, LT, GT, LE, GE, AND, OR, NOT, DOT,
    // punctuation
    LBRACKET, RBRACKET, LBRACE, RBRACE, LPAREN, RPAREN,
    SEMICOLON, COMMA, COLON,
    // special
    NEWLINE, RESERVED, END_OF_FILE, ERROR
};

struct Token {
    TokenType   type;     // token category
    std::string lexeme;   // exact text from the source, e.g. "grid", "50", "and"
    std::string file;     // taken from the last #line marker, e.g. "io.citu"
    int         line;     // 1-based line number
    int         column;   // 1-based column of the first character
};

// keyword dictionary, filled once when the lexer starts
std::unordered_map<std::string, TokenType> keywordTable = {
    {"int", TokenType::KW_INT},       {"float", TokenType::KW_FLOAT},
    {"char", TokenType::KW_CHAR},     {"bool", TokenType::KW_BOOL},
    {"string", TokenType::KW_STRING}, {"void", TokenType::KW_VOID},
    {"const", TokenType::KW_CONST},   {"static", TokenType::KW_STATIC},
    {"auto", TokenType::KW_AUTO},     {"if", TokenType::KW_IF},
    {"else", TokenType::KW_ELSE},     {"switch", TokenType::KW_SWITCH},
    {"case", TokenType::KW_CASE},     {"default", TokenType::KW_DEFAULT},
    {"for", TokenType::KW_FOR},       {"while", TokenType::KW_WHILE},
    {"break", TokenType::KW_BREAK},   {"continue", TokenType::KW_CONTINUE},
    {"return", TokenType::KW_RETURN}, {"struct", TokenType::KW_STRUCT},
    {"print", TokenType::KW_PRINT},   {"input", TokenType::KW_INPUT},
    {"true", TokenType::BOOL_LIT},    {"false", TokenType::BOOL_LIT},
    {"and", TokenType::AND},          {"or", TokenType::OR},
    {"not", TokenType::NOT},
    {"class", TokenType::RESERVED},   {"do", TokenType::RESERVED}
};

std::vector<Token> tokens;   // the whole token stream, written to program.tokens
```

The preprocessor that runs before the lexer keeps a `std::unordered_map<std::string, std::string> macros` (name → replacement text) and a `std::unordered_set<std::string> includedFiles`, which acts as the built-in include guard.

### 2.2 Parse Tree & AST (Parser)

We keep **two** trees:
- The **Parse Tree** follows the grammar exactly. Every non-terminal and every token, including `;`, `NEWLINE`, and brackets, becomes a node. We only use it to produce the `.parsetree` dump and to check that the parser follows the grammar.
- The **AST** throws away the punctuation and the single-child chains (`Expr → OrExpr → ... → PrimaryExpr`), and keeps only what later phases need.

```cpp
struct ParseTreeNode {
    std::string                 symbol;      // "Statement", "DeclBody", or a token name like "INT_LIT"
    bool                        isTerminal;  // true for leaves
    Token                       token;       // only valid when isTerminal == true
    std::vector<ParseTreeNode*> children;    // in left-to-right grammar order
};

enum class ASTKind {
    Program, StructDecl, FuncDecl, Param, Block,
    VarDecl, ArrayDecl, Assign, IncDec, If, While, For, Switch, Case, Default,
    Return, Break, Continue, Print, Input, Call,
    BinaryOp, UnaryOp, Identifier, ArrayAccess, MemberAccess,
    IntLiteral, FloatLiteral, CharLiteral, StringLiteral, BoolLiteral
};

struct ASTNode {
    ASTKind     kind;
    std::string name;          // variable / function / member name
    std::string op;            // "+", "==", "+=", "++" ... for operator nodes
    std::string typeName;      // declared type as written: "int", "Item", "auto"
    std::string literal;       // literal value text for literal nodes

    bool isConst  = false;     // declaration modifiers
    bool isStatic = false;
    bool isAuto   = false;

    std::vector<int>      dims;      // ArrayDecl: declared sizes, e.g. {2, 3} for grid[2][3]
    std::vector<ASTNode*> indices;   // ArrayAccess: one index expression per dimension
    std::vector<ASTNode*> children;  // operands, statements, params, branches ...

    int  line = 0;                   // source line for error messages
    std::string file;

    // filled in by the semantic analyzer (Phase 4)
    std::string resolvedType;        // e.g. "int", "float", "Item"
    struct SymbolEntry* symbol = nullptr;
};
```

For example, `int grid[2][3];` becomes `ArrayDecl { name="grid", typeName="int", dims={2,3} }`, and `grid[r][c]` becomes `ArrayAccess { name="grid", indices={Identifier r, Identifier c} }`. Keeping `dims` and `indices` as vectors means 1D, 2D, and N-D arrays are all handled by the same code. Phase 4 just compares `indices.size()` with `dims.size()`.

### 2.3 Scoped Symbol Table (Semantic Analyzer)

The symbol table is a **tree of hash maps**. Every `{}` block opens a new `Scope` that points back to its parent. To look up a name, we search the current scope's map first, then follow `parentScope` until we reach the global scope. Scopes are not deleted when we leave them, so after analysis the whole tree can still be dumped to `program.symtab` and used by the IR generator.

```cpp
enum class SymbolCategory { Variable, Array, Parameter, Function, StructType, Member };

struct SymbolEntry {
    std::string      name;
    SymbolCategory   category;
    std::string      type;          // "int", "float", "Item", or a signature like "int(int,int)"
    bool             isConst  = false;
    bool             isStatic = false;
    std::vector<int> dims;          // array dimensions, empty for scalars
    int              line = 0;      // declaration line
    int              offset = -1;   // byte offset inside the function's stack frame
                                    // (statics and globals live in .data instead)
    int              size = 0;      // bytes, e.g. 2*3*4 = 24 for int grid[2][3]

    // extra info for functions and structs
    std::vector<std::string> paramTypes;   // Function: parameter types in order
    struct Scope*            memberScope = nullptr;  // StructType: its members
};

struct Scope {
    int                                          scopeId;
    std::string                                  label;        // "global", "main", "for@23" ...
    Scope*                                       parentScope;  // nullptr for global scope
    std::vector<Scope*>                          children;     // nested {} blocks
    std::unordered_map<std::string, SymbolEntry> table;        // name -> entry (O(1) lookup)
    int                                          nextOffset = 0;  // next free byte in the frame
};

class SymbolTable {
    Scope* global;
    Scope* current;
public:
    void         enterScope(const std::string& label);  // push a child of current
    void         exitScope();                           // current = current->parentScope
    bool         insert(const SymbolEntry& e);          // false if already in *current* scope
    SymbolEntry* lookupLocal(const std::string& name);  // redeclaration check
    SymbolEntry* lookup(const std::string& name);       // walks parentScope chain
};
```

**Scope rules:** function parameters share a scope with the function body, and the loop variable declared in a `for` header shares a scope with the loop body. Every other `{}` block (`if`, `else`, `while`, `case`, a bare `{}`) gets its own scope. For Example 2, part of the scope tree looks like this (the `if`/`else` scopes, which hold no declarations, are left out):

```mermaid
flowchart TD
    G["global: printLine, printDivider, acceptReading, main"]
    A["acceptReading: reading (param), validCount (static)"]
    M["main: grid[2][3], sum, count, stopped, row"]
    F1["for r (input loop): r"]
    F2["for c: c"]
    F3["for r (filter loop): r"]
    F4["for c: c, value"]
    W["while: rowTotal"]
    F5["for c: c"]
    G --> A
    G --> M
    M --> F1
    F1 --> F2
    M --> F3
    F3 --> F4
    M --> W
    W --> F5
```

Both loops can use the name `r` because each `for` opens its own scope.

### 2.4 Three-Address Code & Basic Block Graph (IR & Machine-Independent Optimizer)

The IR generator writes a flat list of **quadruples**. Each one has at most one operator and three addresses (two operands and a result).

```cpp
struct Quadruple {
    std::string op;      // "+", "*", "=", "[]=", "=[]", "goto", "ifFalse", "param", "call", "return", "label" ...
    std::string arg1;    // operand 1 (name, temporary, or constant)
    std::string arg2;    // operand 2 (may be empty)
    std::string result;  // destination, jump label, or array name for "[]="
};

std::vector<Quadruple> irCode;   // program.ir is a dump of this vector
```

| TAC form | Quadruple (`op`, `arg1`, `arg2`, `result`) |
|---|---|
| `t1 = a + b` | `(+, a, b, t1)` |
| `t2 = - a` | `(neg, a, , t2)` |
| `x = y` | `(=, y, , x)` |
| `a[i] = x` (i = byte offset) | `([]=, i, x, a)` |
| `x = a[i]` | `(=[], a, i, x)` |
| `L3:` | `(label, , , L3)` |
| `goto L3` | `(goto, , , L3)` |
| `ifFalse t1 goto L3` | `(ifFalse, t1, , L3)` |
| `param x` / `call f, n` | `(param, x, , )` / `(call, f, n, )` |
| `t4 = call f, n` | `(call, f, n, t4)` |
| `return x` | `(return, x, , )` |

The optimizer then splits `irCode` into **basic blocks**: straight-line runs that start at a leader (the first instruction, a jump target, or the instruction right after a jump). The blocks are connected into a **Control Flow Graph**:

```cpp
struct BasicBlock {
    int                             id;
    std::vector<Quadruple>          instrs;
    std::vector<BasicBlock*>        successors;    // CFG edges out
    std::vector<BasicBlock*>        predecessors;  // CFG edges in
    std::unordered_set<std::string> use, def;      // per-block sets
    std::unordered_set<std::string> liveIn, liveOut;  // from liveness analysis
    std::unordered_set<int>         dominators;    // ids of blocks that dominate this one
};

struct ControlFlowGraph {
    std::vector<BasicBlock*> blocks;
    BasicBlock*              entry;
    BasicBlock*              exit;
};

struct Loop {                        // natural loop found from a back edge (tail -> header)
    BasicBlock*              header;
    std::unordered_set<int>  body;   // block ids inside the loop
    BasicBlock*              preheader;   // where LICM moves invariant code
};
```

How each pass uses these structures:
- **Constant folding / propagation:** a `std::unordered_map<std::string, std::string>` from variable to known constant, updated as we walk each block.
- **Dead code elimination:** uses `liveOut`. An assignment to a name that is never read again (and has no side effects) is removed.
- **Loop-invariant code motion:** uses `dominators` to find back edges and build `Loop`s, then moves instructions whose operands don't change inside the loop into the `preheader`. In Example 2, the `t = row * 3` step of `grid[row][c]`'s offset calculation only depends on `row`, so it can be moved out of the inner `for c` loop.

### 2.5 Interference Graph & Register Descriptor Table (Hardware Optimizer)

The target has 16 registers, `R0`–`R15`. We plan to use them like this:

| Registers | Use |
|---|---|
| `R0`–`R3` | function arguments and return value (caller-saved) |
| `R4`–`R10` | general allocation (callee-saved) |
| `R11` | frame pointer (FP) |
| `R12` | scratch (IP) |
| `R13` | stack pointer (SP) |
| `R14` | link register (LR) |
| `R15` | program counter (PC) |

So `R0`–`R10` and `R12` are available to the allocator. `R11`, `R13`, `R14`, and `R15` are reserved.

```cpp
struct LiveRange {
    std::string name;        // virtual temporary or variable: "t0", "sum", "c"
    int         start;       // index of first definition
    int         end;         // index of last use
    int         spillCost;   // uses weighted by loop depth; cheapest gets spilled first
};

struct InterferenceGraph {
    // an edge a - b means a and b are live at the same time,
    // so they must not get the same physical register
    std::unordered_map<std::string, std::unordered_set<std::string>> adj;
    std::unordered_map<std::string, int> colour;   // result: temp -> register number
    void addEdge(const std::string& a, const std::string& b);
};

// Register descriptor: what each physical register holds right now
struct RegisterDescriptor {
    std::array<std::unordered_set<std::string>, 16> holds;  // R0..R15 -> names held
    std::array<bool, 16> dirty;                             // needs to be stored back?
};

// Address descriptor: where the current value of each name can be found
struct AddressDescriptor {
    std::unordered_map<std::string, std::vector<std::string>> locations;  // "sum" -> {"R5", "[SP,#8]"}
};
```

**Allocation steps:**
1. Compute live ranges from the CFG liveness sets.
2. Build the interference graph.
3. Colour it with 12 colours (Chaitin/Briggs style simplification).
4. If a node can't be coloured, spill it to the stack (`STR` after the definition, `LDR` before each use).
5. While emitting code, keep the register and address descriptors up to date so that no value is loaded twice.

Temporaries that are passed as arguments are pre-coloured to `R0`–`R3`.

---

## 3. Intermediate File Formats (Requirement 4)

Every stage writes a plain-text file (apart from the binary `.o` and `.exe`) so that we can look at what each phase produced and diff it in tests. The planned driver command is:

```text
citu program.citu -o program.exe --emit-all
```

`--emit-all` keeps every intermediate file next to the source. Without it, only `program.exe` is kept.

### Running Example

All the outputs below come from this small program. It has a `const` declaration, a `#define` used as an array dimension, a 2D array assignment `grid[1][2] = 50;`, and a `print` call that the linker has to resolve.

**`program.citu`** (line numbers on the left are not part of the file):

```c
 1  // program.citu - small demo used to show every intermediate file
 2  #include "io.citu"
 3  #define COLS 3
 4
 5  int main() {
 6      const int LIMIT = 50;
 7      int grid[2][COLS];
 8      grid[1][2] = 50;    /* row 1, column 2 */
 9      print(grid[1][2]);
10      return 0;
11  }
```

**`io.citu`** (the helper module from [Code Examples](Code_Examples.md#the-iocitu-helper-module)):

```c
 1  // io.citu - helper routines provided by the Citu runtime library
 2  void printLine(string text);
 3  void printDivider();
```

| # | Produced by | File | Kind |
|---|---|---|---|
| 1 | Preprocessor | `program.prep` | text |
| 2 | Lexer | `program.tokens` | text table |
| 3 | Parser | `program.parsetree`, `program.ast` | indented text trees |
| 4 | Semantic analyzer | `program.symtab` | text table |
| 5 | IR generator | `program.ir` | quadruple table / TAC |
| 6 | IR optimizer | `program.opt.ir` | quadruple table / TAC |
| 7 | HW optimizer + code generator | `program.opt.s`, `program.o` | ARM assembly text, ELF32 relocatable object |
| 8 | Linker | `program.exe` | ELF32 executable (+ optional `program.map`) |

---

### 3.1 Preprocessor Output: `program.prep`

**Format rules:**
- Comments are removed. A removed comment becomes a space, or an empty line if it took up the whole line, so line numbers don't shift. Trailing spaces are trimmed.
- `#define` lines are removed and their macros are expanded on whole-word matches (`COLS` → `3`).
- `#include` lines are replaced by the included file's contents.
- `#line N "file"` means "the next line is line N of `file`". The lexer reads these markers to set `Token.file` and `Token.line`. They never become tokens.

```text
#line 1 "program.citu"

#line 1 "io.citu"

void printLine(string text);
void printDivider();
#line 3 "program.citu"


int main() {
    const int LIMIT = 50;
    int grid[2][3];
    grid[1][2] = 50;
    print(grid[1][2]);
    return 0;
}
```

The first empty line is line 1 of `program.citu` (its comment was stripped). Line 2 (`#include`) was replaced by `io.citu`, whose first line is also an empty comment line. After the include we jump back to line 3 of `program.citu`: line 3 is the consumed `#define`, line 4 was already blank, and `int main() {` is line 5, same as in the original file.

---

### 3.2 Lexer Output: `program.tokens`

**Format:** one token per row as `Line:Col | Token Category | Lexeme`. A `# ---- file: ... ----` comment row marks where the tokens switch to a different file. `NEWLINE` lexemes are written as `\n`. Columns are positions in the **preprocessed** line, so the `3` on line 7 (from macro `COLS`) is at column 17.

```text
# Citu token stream
# source : program.citu (via program.prep)
# format : Line:Col | Token Category | Lexeme
# note   : runs of NEWLINE are collapsed into one NEWLINE token
#
# ---- file: io.citu ----
2:1     | KW_VOID      | void
2:6     | IDENTIFIER   | printLine
2:15    | LPAREN       | (
2:16    | KW_STRING    | string
2:23    | IDENTIFIER   | text
2:27    | RPAREN       | )
2:28    | SEMICOLON    | ;
2:29    | NEWLINE      | \n
3:1     | KW_VOID      | void
3:6     | IDENTIFIER   | printDivider
3:18    | LPAREN       | (
3:19    | RPAREN       | )
3:20    | SEMICOLON    | ;
3:21    | NEWLINE      | \n
# ---- file: program.citu ----
5:1     | KW_INT       | int
5:5     | IDENTIFIER   | main
5:9     | LPAREN       | (
5:10    | RPAREN       | )
5:12    | LBRACE       | {
5:13    | NEWLINE      | \n
6:5     | KW_CONST     | const
6:11    | KW_INT       | int
6:15    | IDENTIFIER   | LIMIT
6:21    | ASSIGN       | =
6:23    | INT_LIT      | 50
6:25    | SEMICOLON    | ;
6:26    | NEWLINE      | \n
7:5     | KW_INT       | int
7:9     | IDENTIFIER   | grid
7:13    | LBRACKET     | [
7:14    | INT_LIT      | 2
7:15    | RBRACKET     | ]
7:16    | LBRACKET     | [
7:17    | INT_LIT      | 3
7:18    | RBRACKET     | ]
7:19    | SEMICOLON    | ;
7:20    | NEWLINE      | \n
8:5     | IDENTIFIER   | grid
8:9     | LBRACKET     | [
8:10    | INT_LIT      | 1
8:11    | RBRACKET     | ]
8:12    | LBRACKET     | [
8:13    | INT_LIT      | 2
8:14    | RBRACKET     | ]
8:16    | ASSIGN       | =
8:18    | INT_LIT      | 50
8:20    | SEMICOLON    | ;
8:21    | NEWLINE      | \n
9:5     | KW_PRINT     | print
9:10    | LPAREN       | (
9:11    | IDENTIFIER   | grid
9:15    | LBRACKET     | [
9:16    | INT_LIT      | 1
9:17    | RBRACKET     | ]
9:18    | LBRACKET     | [
9:19    | INT_LIT      | 2
9:20    | RBRACKET     | ]
9:21    | RPAREN       | )
9:22    | SEMICOLON    | ;
9:23    | NEWLINE      | \n
10:5    | KW_RETURN    | return
10:12   | INT_LIT      | 0
10:13   | SEMICOLON    | ;
10:14   | NEWLINE      | \n
11:1    | RBRACE       | }
11:2    | NEWLINE      | \n
12:1    | END_OF_FILE  | <eof>
#
# total: 67 tokens (0 errors)
```

Lexer errors use the same location format, for example `program.citu:8:21: error: unterminated string literal`.

---

### 3.3 Parser Output: `program.parsetree` and `program.ast`

#### `program.parsetree`

**Format:** one node per line, indented two spaces per level. Non-terminals are printed by name, and terminals as `TOKEN "lexeme"`. `Statement` and `FunctionDecl` nodes show their source line.

The real file prints every single-child expression chain in full. Here we print the chain in full once (for `50` in the `LIMIT` declaration) and shorten the rest to `Expr =>* ...` to keep the document readable.

```text
Program
  PreprocessorList                      (empty: directives handled by the preprocessor)
  DeclList
    TopLevelDecl
      FunctionDecl                      [io.citu line 2]
        ReturnType
          KW_VOID "void"
        IDENTIFIER "printLine"
        LPAREN "("
        ParamList
          Param
            Type
              PrimitiveType
                KW_STRING "string"
            IDENTIFIER "text"
        RPAREN ")"
        FunctionTail
          SEMICOLON ";"
          NEWLINE "\n"
    TopLevelDecl
      FunctionDecl                      [io.citu line 3]
        ReturnType
          KW_VOID "void"
        IDENTIFIER "printDivider"
        LPAREN "("
        RPAREN ")"
        FunctionTail
          SEMICOLON ";"
          NEWLINE "\n"
    TopLevelDecl
      FunctionDecl                      [line 5]
        ReturnType
          Type
            PrimitiveType
              KW_INT "int"
        IDENTIFIER "main"
        LPAREN "("
        RPAREN ")"
        FunctionTail
          Block
            LBRACE "{"
            NEWLINE "\n"
            StmtList
              Statement                 [line 6]
                SimpleStmt
                  VarDeclStmt
                    VarDecl
                      DeclBody
                        KW_CONST "const"
                        Type
                          PrimitiveType
                            KW_INT "int"
                        IDENTIFIER "LIMIT"
                        ASSIGN "="
                        Expr
                          OrExpr
                            AndExpr
                              EqualityExpr
                                RelationalExpr
                                  AdditiveExpr
                                    MultiplicativeExpr
                                      UnaryExpr
                                        PostfixExpr
                                          PrimaryExpr
                                            INT_LIT "50"
                SEMICOLON ";"
                NEWLINE "\n"
              Statement                 [line 7]
                SimpleStmt
                  VarDeclStmt
                    VarDecl
                      DeclBody
                        Type
                          PrimitiveType
                            KW_INT "int"
                        IDENTIFIER "grid"
                        ArrayDimsDecl
                          LBRACKET "["
                          INT_LIT "2"
                          RBRACKET "]"
                          LBRACKET "["
                          INT_LIT "3"
                          RBRACKET "]"
                SEMICOLON ";"
                NEWLINE "\n"
              Statement                 [line 8]
                SimpleStmt
                  AssignStmt
                    LValue
                      IDENTIFIER "grid"
                      ArrayDimsAccess
                        LBRACKET "["
                        Expr =>* PrimaryExpr
                          INT_LIT "1"
                        RBRACKET "]"
                        LBRACKET "["
                        Expr =>* PrimaryExpr
                          INT_LIT "2"
                        RBRACKET "]"
                    AssignOp
                      ASSIGN "="
                    Expr =>* PrimaryExpr
                      INT_LIT "50"
                SEMICOLON ";"
                NEWLINE "\n"
              Statement                 [line 9]
                SimpleStmt
                  IOStmt
                    KW_PRINT "print"
                    LPAREN "("
                    ArgList
                      Expr =>* PostfixExpr
                        PrimaryExpr
                          IDENTIFIER "grid"
                        ArrayDimsAccess
                          LBRACKET "["
                          Expr =>* PrimaryExpr
                            INT_LIT "1"
                          RBRACKET "]"
                          LBRACKET "["
                          Expr =>* PrimaryExpr
                            INT_LIT "2"
                          RBRACKET "]"
                    RPAREN ")"
                SEMICOLON ";"
                NEWLINE "\n"
              Statement                 [line 10]
                SimpleStmt
                  ReturnStmt
                    KW_RETURN "return"
                    Expr =>* PrimaryExpr
                      INT_LIT "0"
                SEMICOLON ";"
                NEWLINE "\n"
            RBRACE "}"
          NEWLINE "\n"
  END_OF_FILE "<eof>"
```

#### `program.ast`

**Format:** same indentation style, but only meaningful nodes are kept. Each node prints its kind, then its attributes as `key=value`, then `@line`. Declarations of arrays become `ArrayDecl` with a `dims` list, and indexed uses become `ArrayAccess` with one child per index.

```text
Program
  FuncDecl name=printLine returns=void prototype=true @io.citu:2
    Param name=text type=string
  FuncDecl name=printDivider returns=void prototype=true @io.citu:3
  FuncDecl name=main returns=int @5
    Block
      VarDecl name=LIMIT type=int const=true @6
        IntLiteral value=50
      ArrayDecl name=grid type=int dims=[2][3] @7
      Assign op="=" @8
        ArrayAccess name=grid indices=2
          IntLiteral value=1
          IntLiteral value=2
        IntLiteral value=50
      Print args=1 @9
        ArrayAccess name=grid indices=2
          IntLiteral value=1
          IntLiteral value=2
      Return @10
        IntLiteral value=0
```

---

### 3.4 Semantic Analyzer Output: `program.symtab`

**Format:** one row per symbol, grouped by scope in creation order, with the columns `ScopeID | Parent | Name | Category | Type | Dimensions | Const | Static | Line | Offset`. `Offset` is the byte offset inside the function's stack frame (`-` for functions and types). Statics and globals show their data label, like `.data:acceptReading.validCount`. Sizes follow Part A: `int` = 4 bytes, so `grid` takes 2 × 3 × 4 = 24 bytes.

```text
# Citu symbol table - program.citu
# scope tree: 0 (global) -> 1 (main)
#
ScopeID | Parent | Name         | Category | Type         | Dimensions | Const | Static | Line      | Offset
--------+--------+--------------+----------+--------------+------------+-------+--------+-----------+-------
0       | -      | printLine    | function | void(string) | -          | no    | no     | io.citu:2 | -
0       | -      | printDivider | function | void()       | -          | no    | no     | io.citu:3 | -
0       | -      | main         | function | int()        | -          | no    | no     | 5         | -
1       | 0      | LIMIT        | variable | int          | -          | yes   | no     | 6         | 0
1       | 0      | grid         | array    | int          | [2][3]     | no    | no     | 7         | 4
#
# scope 1 (main) frame size: 28 bytes  (LIMIT 4 + grid 24)
# checks passed: grid[1][2] -> 2 indices for 2 dims, 1 < 2 and 2 < 3 (in bounds)
#                print(int) -> resolved to runtime routine __citu_print_int
#                main() returns int on every path
# 0 errors, 1 warning
#   program.citu:6: warning: constant 'LIMIT' is declared but never used
```

Prototype parameters (like `text` in `printLine`) don't open a scope, because a prototype has no body.

---

### 3.5 IR Generator Output: `program.ir`

**Format:** a numbered quadruple table (`op | arg1 | arg2 | result`) with the same instruction written as readable TAC in the last column. In `a[i]`, `i` is a **byte offset** from the start of `a`.

For an array declared as `T a[d1][d2]...[dn]`, the row-major offset is

$$
\text{offset}(i_1, \dots, i_n) = \big( (\dots((i_1 \cdot d_2 + i_2) \cdot d_3 + i_3) \dots ) \cdot d_n + i_n \big) \times \text{sizeof}(T)
$$

For `grid[1][2]` with `dims = [2][3]` and `int` = 4 bytes, that gives `(1*3 + 2) * 4 = 20`. The generator doesn't simplify anything yet. It emits one temporary per step, just as the formula reads.

```text
# Citu IR (three-address code, quadruples) - UNOPTIMIZED
# source: program.citu
#
#  #  | op       | arg1              | arg2 | result | TAC
# ----+----------+-------------------+------+--------+--------------------------------
   0  | func     | main              | 0    |        | func main, 0
   1  | =        | 50                |      | LIMIT  | LIMIT = 50
   2  | *        | 1                 | 3    | t0     | t0 = 1 * 3          # row * COLS
   3  | +        | t0                | 2    | t1     | t1 = t0 + 2         # + column
   4  | *        | t1                | 4    | t2     | t2 = t1 * 4         # * sizeof(int)
   5  | []=      | t2                | 50   | grid   | grid[t2] = 50
   6  | *        | 1                 | 3    | t3     | t3 = 1 * 3
   7  | +        | t3                | 2    | t4     | t4 = t3 + 2
   8  | *        | t4                | 4    | t5     | t5 = t4 * 4
   9  | =[]      | grid              | t5   | t6     | t6 = grid[t5]
  10  | param    | t6                |      |        | param t6
  11  | call     | __citu_print_int  | 1    |        | call __citu_print_int, 1
  12  | call     | __citu_print_endl | 0    |        | call __citu_print_endl, 0
  13  | return   | 0                 |      |        | return 0
  14  | endfunc  | main              |      |        | endfunc main
```

`print(x)` is lowered to one typed runtime call per argument (`__citu_print_int`, `__citu_print_float`, `__citu_print_string`, ...), followed by `__citu_print_endl` for the newline.

---

### 3.6 IR Optimizer Output: `program.opt.ir`

**Format:** same table as `program.ir`, plus a header listing the passes that ran and what each one changed.

```text
# Citu IR (three-address code, quadruples) - OPTIMIZED
# source: program.ir
# CFG   : 1 basic block (B0: quads 0-14), no loops
#
# pass log:
#   constant-folding     : t0 = 1*3 -> 3,  t1 = 3+2 -> 5,  t2 = 5*4 -> 20
#                          t3 = 1*3 -> 3,  t4 = 3+2 -> 5,  t5 = 5*4 -> 20
#   constant-propagation : grid[t2] -> grid[20],  grid[t5] -> grid[20]
#   dead-code-elim       : removed quads 1-4, 6-8  (t0..t5 no longer used;
#                          'LIMIT = 50' is a dead store, LIMIT is never read)
#   loop-invariant-motion: nothing to do (no loops)
#
#  #  | op       | arg1              | arg2 | result | TAC
# ----+----------+-------------------+------+--------+--------------------------------
   0  | func     | main              | 0    |        | func main, 0
   1  | []=      | 20                | 50   | grid   | grid[20] = 50
   2  | =[]      | grid              | 20   | t6     | t6 = grid[20]
   3  | param    | t6                |      |        | param t6
   4  | call     | __citu_print_int  | 1    |        | call __citu_print_int, 1
   5  | call     | __citu_print_endl | 0    |        | call __citu_print_endl, 0
   6  | return   | 0                 |      |        | return 0
   7  | endfunc  | main              |      |        | endfunc main
```

So the whole 2D index calculation collapses to the single constant offset `grid[20] = 50`. 15 quadruples go down to 8.

---

### 3.7 Hardware Optimizer & Code Generator Output: `program.opt.s` and `program.o`

#### `program.opt.s` (target assembly)

**Format:** GNU-style ARM assembly (`@` starts a comment). The header comment records the register allocation and the stack frame layout, so the file can be checked against `program.symtab`. Locals are addressed as **base + offset** from `SP`. `grid` starts at `[SP, #4]` (its symtab offset), so `grid[20]` is at `SP + 4 + 20 = [SP, #24]`.

```text
@ program.opt.s - generated by citu (Phase 7 backend)
@ target   : ARMv7-A, A32 instruction set, little-endian
@ regalloc : main
@              t6        -> R0   (pre-coloured: 1st argument of __citu_print_int)
@              const 50  -> R0   (coalesced with t6, same value)
@ frame    : LIMIT [SP,#0] (unused after DCE), grid [SP,#4]..[SP,#27]
@            28 bytes, rounded up to 32 to keep SP 8-byte aligned
@ peephole : 'LDR R0, [SP, #24]' after 'STR R0, [SP, #24]' removed (value already in R0)

        .file   "program.citu"
        .text
        .align  2
        .global main
        .extern __citu_print_int
        .extern __citu_print_endl

main:
        PUSH    {R4, LR}            @ save return address (R4 only keeps SP 8-byte aligned)
        SUB     SP, SP, #32         @ allocate the stack frame
        MOV     R0, #50             @ R0 <- 50
        STR     R0, [SP, #24]       @ grid[20] = 50   (SP + grid offset 4 + element offset 20)
        BL      __citu_print_int    @ print(t6): t6 is already in R0
        BL      __citu_print_endl   @ newline
        MOV     R0, #0              @ return value 0
        ADD     SP, SP, #32         @ free the stack frame
        POP     {R4, PC}            @ restore and return
```

Without the peephole pass there would be an `LDR R0, [SP, #24]` right after the `STR`, reading back the value that's already in `R0`. Instruction scheduling and the cache-friendly loop rewrite have nothing to do in this example, since there are no loads to hide and no loops.

#### `program.o` (relocatable object file)

**Format:** standard **ELF32 relocatable object** for ARM. It's a binary file, so below is the readable dump our tool will print (`citu --dump-obj program.o`). Calls to symbols outside this file are encoded with a placeholder word (`EBFFFFFE`) and get a relocation entry, which the linker fills in later.

```text
program.o - ELF32 relocatable (REL), ARM, little-endian

[Sections]
  Idx  Name        Size        Align  Flags
  1    .text       0x00000024  4      ALLOC, EXEC
  2    .data       0x00000000  4      ALLOC, WRITE
  3    .bss        0x00000000  4      ALLOC, WRITE
  4    .rodata     0x00000000  4      ALLOC
  5    .symtab     -           4      -
  6    .strtab     -           1      -
  7    .rel.text   -           4      -

[.text]
  Offset    Word        Instruction
  00000000  E92D4010    PUSH  {R4, LR}
  00000004  E24DD020    SUB   SP, SP, #32
  00000008  E3A00032    MOV   R0, #50
  0000000C  E58D0018    STR   R0, [SP, #24]
  00000010  EBFFFFFE    BL    __citu_print_int      <- relocation needed
  00000014  EBFFFFFE    BL    __citu_print_endl     <- relocation needed
  00000018  E3A00000    MOV   R0, #0
  0000001C  E28DD020    ADD   SP, SP, #32
  00000020  E8BD8010    POP   {R4, PC}

[Symbol table]
  Num  Value     Size  Type    Bind    Section  Name
  0    00000000  0     FILE    LOCAL   ABS      program.citu
  1    00000000  36    FUNC    GLOBAL  .text    main
  2    00000000  0     NOTYPE  GLOBAL  UNDEF    __citu_print_int
  3    00000000  0     NOTYPE  GLOBAL  UNDEF    __citu_print_endl

[Relocations for .text]
  Offset    Type        Symbol
  00000010  R_ARM_CALL  __citu_print_int
  00000014  R_ARM_CALL  __citu_print_endl
```

`printLine` and `printDivider` were declared through `#include "io.citu"` but never called, so they don't appear in the object file at all. String literals would go in `.rodata`, and `static` locals (like `validCount` in Example 2) in `.data` as `LOCAL` symbols named `function.variable`.

---

### 3.8 Linker Output: `program.exe`

**Format:** a statically linked **ELF32 executable** for ARM. We use the `.exe` extension to keep the file names consistent, but the file runs on ARM Linux (a Raspberry Pi, or `qemu-arm` on a PC). The linker reads `program.o` plus the runtime archive `libcitu.a`, which contains:

| Archive member | Defines |
|---|---|
| `crt0.o` | `_start`: calls `main`, then passes its return value to the `exit` system call |
| `print.o` | `__citu_print_int`, `__citu_print_float`, `__citu_print_char`, `__citu_print_bool`, `__citu_print_string`, `__citu_print_endl` |
| `input.o` | `__citu_input_int`, `__citu_input_float`, `__citu_input_char`, `__citu_input_bool`, `__citu_input_string` |
| `io.o` | `printLine`, `printDivider` (the bodies behind `io.citu`) |

An archive member is only linked in if it defines a symbol that is still undefined, so unused library code doesn't end up in the executable. With `--map`, the linker also writes a link map. Here is the linker's report for our example:

```text
$ citu-ld program.o -L lib -lcitu -o program.exe --map program.map

[Input files]
  program.o
  lib/libcitu.a(crt0.o)     always linked (defines entry point _start)
  lib/libcitu.a(print.o)    linked: resolves __citu_print_int, __citu_print_endl
  lib/libcitu.a(input.o)    skipped: no input() calls
  lib/libcitu.a(io.o)       skipped: printLine / printDivider never called

[Symbol resolution]
  Symbol              Referenced in   Defined in   Address
  _start              (entry)         crt0.o       0x00010000
  main                crt0.o          program.o    0x00010010
  __citu_print_int    program.o       print.o      0x00010034
  __citu_print_endl   program.o       print.o      0x00010090

[Relocations applied]   (BL offset = (target - (site + 8)) / 4)
  Site        Type        Symbol              Target      Old word   New word
  0x00010000  R_ARM_CALL  main                0x00010010  EBFFFFFE   EB000002
  0x00010020  R_ARM_CALL  __citu_print_int    0x00010034  EBFFFFFE   EB000003
  0x00010024  R_ARM_CALL  __citu_print_endl   0x00010090  EBFFFFFE   EB000019

[Output: program.exe]
  ELF Header
    Class        : ELF32
    Data         : little-endian
    Type         : EXEC (executable file)
    Machine      : ARM
    Entry point  : 0x00010000 (_start)
  Program Headers
    Type   VirtAddr    MemSize     Flags   Contents
    LOAD   0x00010000  0x000000B8  R-X     .text  (_start, main, print.o)
  Memory layout of .text
    0x00010000 - 0x0001000F   _start              crt0.o    (16 bytes)
    0x00010010 - 0x00010033   main                program.o (36 bytes)
    0x00010034 - 0x0001008F   __citu_print_int    print.o   (92 bytes)
    0x00010090 - 0x000100B7   __citu_print_endl   print.o   (40 bytes)
  Undefined symbols: none
  Result: OK

$ qemu-arm ./program.exe
50
```

If a function declared in an included module is called but no object file or archive member defines it, the linker stops with an error like `citu-ld: undefined reference to 'printLine' (referenced in program.o, .text+0x18)`.

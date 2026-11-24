# Citu Language Grammar (Phase 1 Requirement 2)

> **Navigation:** [Master Spec](Citu_Compiler_Specification.md) · [Code Examples](Code_Examples.md) · **Language Grammar** · [Language & Compiler Specification](Language_Specification.md) · [Phase 3 Parser & AST Design](Phase3_Parser_and_AST_Design.md) · [Phase 4 Semantic Analyzer Design](Phase4_Semantic_Analyzer_Design.md)

This document defines the **Lexical Rules** (Part A) and the **Syntax Rules & Context-Free Grammar in EBNF** (Part B) for the **Citu** procedural language.

---

## Part A: Lexical Rules (Tokens & Allowed Features)

### A.1 Strict Line & Declaration Rules

Citu is **line-oriented**. Unlike C/C++, the lexer does not discard line breaks; it emits a `NEWLINE` token at the end of every logical line so the parser can enforce clean, one-line statements:

| Example Code | Allowed? | Reason |
| :--- | :---: | :--- |
| `int x = 5;` | ✅ Yes | Single variable declaration, one statement on the line, ends with `;` + `NEWLINE`. |
| `int x, y = 5;` | ❌ No | Only **one variable** may be declared per statement. |
| `int x = 5; int y = 6;` | ❌ No | Only **one statement** per line (`;` must be followed by `NEWLINE`). |

**Additional Line & Formatting Rules:**
- Every simple statement must fit on a single line.
- Every block's opening `{` goes on the same line as its header (`int main() {`, `if (x > 0) {`, `case 'A': {`), and its closing `}` goes on its own line.
- `else` and `else if` appear on the same line as the closing `}` of the preceding block (`} else if (...) {`, `} else {`).
- The two `;` inside a `for (...)` header separate loop clauses rather than terminating lines, so they do not require a `NEWLINE`.
- Blank lines and comment-only lines are allowed anywhere; consecutive line breaks are collapsed into a single `NEWLINE` token.

---

### A.2 Excluded C++ Features

To keep Citu strictly procedural and simple to compile, the following C++ features are **excluded**:

- **No `class` or OOP** (no methods, constructors, destructors, access specifiers, or `new` / `delete`).
- **No inheritance**.
- **No `do-while` loops** (use `while` or `for` instead).
- **No comma declarations** (`int a, b;`) and **no brace initializer lists** (`{1, 2, 3}`).
- **No `++` or `--` inside larger expressions** (`x++` and `++x` are standalone statements only).

> [!NOTE]
> `class` and `do` are still recognized by the lexer as `RESERVED` tokens so the parser can print a clear message (*"`class` is not supported in Citu"*) instead of a generic syntax error.

---

### A.3 Reserved Keywords (27 Total)

| Category | Keywords | Notes |
| :--- | :--- | :--- |
| **Primitive Data Types** | `int`, `float`, `char`, `bool`, `string`, `void` | `int` (32-bit signed), `float` (32-bit IEEE-754), `char` (1 byte), `bool` (1 byte), `string` (runtime string pointer). `void` is for function return types only. |
| **Modifiers** | `const`, `static`, `auto` | `const` and `auto` require same-line initialization (`= Expr`). `static` locals persist across calls. |
| **Control Flow** | `if`, `else`, `switch`, `case`, `default` | Every branch and `case` requires its own `{ ... }` block. |
| **Loops & Jumps** | `for`, `while`, `break`, `continue`, `return` | `break` exits a loop or `switch`; `continue` skips to the next loop iteration. |
| **User Types & Built-in I/O** | `struct`, `print`, `input` | `print(a, b, ...)` outputs one or more values; `input(x)` reads into an lvalue. |
| **Booleans & Word Operators** | `true`, `false`, `and`, `or`, `not` | `and` aliases `&&`, `or` aliases `\|\|`, and `not` aliases `!`. |

---

### A.4 Operators & Punctuation

| Category | Symbols | Token Names |
| :--- | :--- | :--- |
| **Arithmetic** | `+` &nbsp; `-` &nbsp; `*` &nbsp; `/` &nbsp; `%` | `PLUS`, `MINUS`, `STAR`, `SLASH`, `PERCENT` |
| **Increment / Decrement** | `++` &nbsp; `--` | `INC`, `DEC` |
| **Assignment** | `=` &nbsp; `+=` &nbsp; `-=` | `ASSIGN`, `PLUS_ASSIGN`, `MINUS_ASSIGN` |
| **Relational & Equality** | `==` &nbsp; `!=` &nbsp; `<` &nbsp; `>` &nbsp; `<=` &nbsp; `>=` | `EQ`, `NEQ`, `LT`, `GT`, `LE`, `GE` |
| **Logical** | `&&` (`and`) &nbsp; `\|\|` (`or`) &nbsp; `!` (`not`) | `AND`, `OR`, `NOT` |
| **Member & Array Access** | `.` &nbsp; `[` &nbsp; `]` | `DOT`, `LBRACKET`, `RBRACKET` |
| **Delimiters** | `{` &nbsp; `}` &nbsp; `(` &nbsp; `)` &nbsp; `;` &nbsp; `:` &nbsp; `,` | `LBRACE`, `RBRACE`, `LPAREN`, `RPAREN`, `SEMICOLON`, `COLON`, `COMMA` |

- **Longest-Match Rule:** Multi-character operators (`==`, `!=`, `<=`, `>=`, `+=`, `-=`, `++`, `--`, `&&`, `||`) are always tokenized as a single token before single-character operators.
- **Comma Restriction:** `,` (`COMMA`) is only valid inside function parameter lists, function call argument lists, and `print(...)` argument lists.
- **Colon Restriction:** `:` (`COLON`) is only used after `case` labels and `default` inside `switch`.

---

### A.5 Comments & Preprocessor Directives

| Construct | Syntax | Behavior |
| :--- | :--- | :--- |
| **Single-Line Comment** | `// comment` | Stripped by the preprocessor up to the end of the line. |
| **Multi-Line Comment** | `/* comment */` | Stripped by the preprocessor (non-nesting; unclosed `/*` is an error). |
| **File Inclusion** | `#include "file.citu"` | Textually inserts `file.citu` once (built-in include guard). |
| **Macro Definition** | `#define NAME value` | Replaces whole-word occurrences of `NAME` with `value` outside string/char literals. |

---

### A.6 Token Regular Expressions

```text
# Character Classes
LETTER         = [A-Za-z_]
DIGIT          = [0-9]
ESCAPE         = \\[ntr0\\'"]

# Identifiers & Literals
IDENTIFIER     = LETTER ( LETTER | DIGIT )*
INT_LIT        = 0 | [1-9] DIGIT*
FLOAT_LIT      = DIGIT+ \. DIGIT+
CHAR_LIT       = ' ( [^'\\\n] | ESCAPE ) '
STRING_LIT     = " ( [^"\\\n] | ESCAPE )* "
BOOL_LIT       = true | false

# Line & Whitespace Handling
NEWLINE        = \n
WHITESPACE     = [ \t]+
LINE_COMMENT   = // [^\n]*
BLOCK_COMMENT  = /\* ( [^*] | \*+ [^*/] )* \*+ /
```

**Lexical Scanning Notes:**
1. **Identifiers vs. Keywords:** Any lexeme matching `IDENTIFIER` is looked up in the keyword hash table first; if found, its keyword token (`KW_INT`, `BOOL_LIT`, `AND`, etc.) is emitted instead of `IDENTIFIER`.
2. **Numbers:** `FLOAT_LIT` requires digits on both sides of `.` (`3.14` is valid; `.5` and `3.` are rejected). Negative numbers like `-5` are tokenized as unary `MINUS` followed by `INT_LIT`.
3. **Newlines:** Consecutive `\n` characters are collapsed into one `NEWLINE` token, and leading newlines at the start of a file are ignored.

---

## Part B: Syntax Rules & Context-Free Grammar (EBNF)

### B.1 EBNF Notation

| Notation | Meaning |
| :--- | :--- |
| `NonTerminal -> ...` | Production rule defining `NonTerminal` |
| `"keyword"` or `"+"` | Literal keyword, operator, or punctuation token |
| `IDENTIFIER`, `INT_LIT`, `NEWLINE` | Lexical token categories from Part A |
| `( ... )?` | Optional (0 or 1 time) |
| `( ... )*` | Repetition (0 or more times) |
| `( ... )+` | Repetition (1 or more times) |
| `A \| B` | Choice between alternative productions |

---

### B.2 Complete Context-Free Grammar (Grouped by Construct)

#### 1. Program & Preprocessor Structure

Every Citu source file starts with optional preprocessor directives (`#include`, `#define`), followed by top-level struct, function, or global variable declarations.

```ebnf
Program
    -> PreprocessorList DeclList END_OF_FILE

PreprocessorList
    -> ( PreprocessorDirective )*

PreprocessorDirective
    -> IncludeDirective
     | DefineDirective

IncludeDirective
    -> "#include" STRING_LIT NEWLINE

DefineDirective
    -> "#define" IDENTIFIER MacroBody NEWLINE

MacroBody
    -> ( AnyTokenExceptNewline )+

DeclList
    -> ( TopLevelDecl | NEWLINE )*

TopLevelDecl
    -> StructDecl
     | FunctionDecl
     | GlobalVarDecl

GlobalVarDecl
    -> VarDecl ";" NEWLINE
```

---

#### 2. Data Types, Structs & Functions

Structs group related fields under one type name (without methods or inheritance). Functions either define a braced body (`Block`) or end with `;` as a header prototype (such as in `io.citu`).

```ebnf
Type
    -> PrimitiveType
     | IDENTIFIER

PrimitiveType
    -> "int"
     | "float"
     | "char"
     | "bool"
     | "string"

ReturnType
    -> Type
     | "void"

StructDecl
    -> "struct" IDENTIFIER "{" NEWLINE MemberList "}" ";" NEWLINE

MemberList
    -> ( NEWLINE )* MemberDecl ( MemberDecl | NEWLINE )*

MemberDecl
    -> Type IDENTIFIER ( ArrayDimsDecl )? ";" NEWLINE

FunctionDecl
    -> ReturnType IDENTIFIER "(" ( ParamList )? ")" FunctionTail

FunctionTail
    -> Block NEWLINE
     | ";" NEWLINE

ParamList
    -> Param ( "," Param )*

Param
    -> ( "const" )? Type IDENTIFIER ( ArrayDimsDecl )?
```

---

#### 3. Blocks & Statements (Mandatory `{}` & One Statement Per Line)

Every block is enclosed in `{` and `}`, and every simple statement ends with `";"` immediately followed by `NEWLINE`.

```ebnf
Block
    -> "{" NEWLINE StmtList "}"

StmtList
    -> ( Statement | NEWLINE )*

Statement
    -> SimpleStmt ";" NEWLINE
     | CompoundStmt NEWLINE

SimpleStmt
    -> VarDeclStmt
     | AssignStmt
     | FuncCallStmt
     | IOStmt
     | ReturnStmt
     | BreakStmt
     | ContinueStmt

CompoundStmt
    -> IfStmt
     | WhileStmt
     | ForStmt
     | SwitchStmt
     | Block
```

---

#### 4. Variable Declarations & Multidimensional Arrays

Only **one variable** can be declared per statement (`DeclBody` has a single `IDENTIFIER` and no comma list). `const` and `auto` require `= Expr` on the same line. `ArrayDimsDecl` supports 1D, 2D, and N-D arrays (`int arr[5];`, `int grid[2][3];`).

```ebnf
VarDeclStmt
    -> VarDecl

VarDecl
    -> ( "static" )? DeclBody

DeclBody
    -> "const" ( Type | "auto" ) IDENTIFIER "=" Expr
     | "auto" IDENTIFIER "=" Expr
     | Type IDENTIFIER ( ArrayDimsDecl | ( "=" Expr )? )

ArrayDimsDecl
    -> ( "[" INT_LIT "]" )+
```

---

#### 5. Assignments, LValues, Function Calls & Built-in I/O

`LValue` supports plain variables (`x`), multidimensional array elements (`grid[r][c]`), struct members (`laptop.price`), and combinations (`items[i].price`).

```ebnf
AssignStmt
    -> LValue AssignOp Expr
     | LValue IncDecOp
     | IncDecOp LValue

AssignOp
    -> "="
     | "+="
     | "-="

IncDecOp
    -> "++"
     | "--"

LValue
    -> IDENTIFIER ( ArrayDimsAccess )? ( "." IDENTIFIER ( ArrayDimsAccess )? )*

ArrayDimsAccess
    -> ( "[" Expr "]" )+

FuncCallStmt
    -> FuncCall

FuncCall
    -> IDENTIFIER "(" ( ArgList )? ")"

ArgList
    -> Expr ( "," Expr )*

IOStmt
    -> "print" "(" ( ArgList )? ")"
     | "input" "(" LValue ")"
```

---

#### 6. Control Flow (`if`, `while`, `for`, `switch`) & Jump Statements

Every branch (`if`, `else if`, `else`), loop (`while`, `for`), and switch case (`case`, `default`) requires a `Block` (`{ ... }`).

```ebnf
IfStmt
    -> "if" "(" Expr ")" Block
       ( "else" "if" "(" Expr ")" Block )*
       ( "else" Block )?

WhileStmt
    -> "while" "(" Expr ")" Block

ForStmt
    -> "for" "(" ( ForInit )? ";" ( Expr )? ";" ( ForUpdate )? ")" Block

ForInit
    -> VarDecl
     | AssignStmt

ForUpdate
    -> AssignStmt

SwitchStmt
    -> "switch" "(" Expr ")" "{" NEWLINE CaseList "}"

CaseList
    -> ( CaseClause | NEWLINE )* ( DefaultClause ( NEWLINE )* )?

CaseClause
    -> "case" CaseLabel ":" Block NEWLINE

DefaultClause
    -> "default" ":" Block NEWLINE

CaseLabel
    -> INT_LIT
     | "-" INT_LIT
     | CHAR_LIT

ReturnStmt
    -> "return" ( Expr )?

BreakStmt
    -> "break"

ContinueStmt
    -> "continue"
```

---

#### 7. Expressions & Operator Precedence Hierarchy

Expression rules are layered from **lowest precedence** (`OrExpr`) at the top to **highest precedence** (`PostfixExpr` and `PrimaryExpr`) at the bottom.

```ebnf
Expr
    -> OrExpr

OrExpr
    -> AndExpr ( ( "||" | "or" ) AndExpr )*

AndExpr
    -> EqualityExpr ( ( "&&" | "and" ) EqualityExpr )*

EqualityExpr
    -> RelationalExpr ( ( "==" | "!=" ) RelationalExpr )?

RelationalExpr
    -> AdditiveExpr ( ( "<" | ">" | "<=" | ">=" ) AdditiveExpr )?

AdditiveExpr
    -> MultiplicativeExpr ( ( "+" | "-" ) MultiplicativeExpr )*

MultiplicativeExpr
    -> UnaryExpr ( ( "*" | "/" | "%" ) UnaryExpr )*

UnaryExpr
    -> ( "!" | "not" | "-" ) UnaryExpr
     | PostfixExpr

PostfixExpr
    -> PrimaryExpr ( ArrayDimsAccess | "." IDENTIFIER )*

PrimaryExpr
    -> INT_LIT
     | FLOAT_LIT
     | CHAR_LIT
     | STRING_LIT
     | BOOL_LIT
     | FuncCall
     | IDENTIFIER
     | "(" Expr ")"
```

---

### B.3 Summary of Operator Precedence & Associativity

| Precedence | Operators | Description | Associativity |
| :---: | :--- | :--- | :---: |
| **1 (Lowest)** | `\|\|`, `or` | Logical OR | Left-to-right |
| **2** | `&&`, `and` | Logical AND | Left-to-right |
| **3** | `==`, `!=` | Equality / Inequality | Non-associative (`a == b == c` is invalid) |
| **4** | `<`, `>`, `<=`, `>=` | Relational comparisons | Non-associative (`a < b < c` is invalid) |
| **5** | `+`, `-` | Addition / Subtraction | Left-to-right |
| **6** | `*`, `/`, `%` | Multiplication / Division / Modulo | Left-to-right |
| **7** | `!`, `not`, `-` | Unary logical NOT & arithmetic negation | Right-to-left |
| **8 (Highest)** | `[]`, `.`, `()` | Array indexing, struct member access, function call | Left-to-right |

---

### B.4 How the Grammar Enforces Citu's Core Rules

1. **One Statement Per Line:**
   `Statement -> SimpleStmt ";" NEWLINE` requires a `NEWLINE` right after every semicolon. Putting two statements on one line (`int x = 5; int y = 6;`) fails immediately because the token after `;` is `KW_INT`, not `NEWLINE`.
2. **Single Variable Declaration:**
   `DeclBody` contains a single `IDENTIFIER` with no `,` loop. Writing `int x, y = 5;` fails when the parser sees `,` instead of `;` or `=`.
3. **Mandatory `{}` Scopes:**
   `IfStmt`, `WhileStmt`, `ForStmt`, `CaseClause`, `DefaultClause`, and `FunctionTail` all require `Block` (`"{" NEWLINE StmtList "}"`), so braceless bodies (`if (x > 0) y = 1;`) cannot be derived.
4. **Multidimensional Arrays:**
   `ArrayDimsDecl -> ( "[" INT_LIT "]" )+` allows any number of compile-time dimensions (`int grid[2][3];`), and `ArrayDimsAccess -> ( "[" Expr "]" )+` allows matching N-dimensional indexing (`grid[r][c]`).

---

### B.5 Parsing Strategy Notes (LL(1) with 2-Token Lookahead)

Our recursive-descent parser is LL(1) everywhere except for two places where it peeks one token ahead (`LL(2)`):

1. **Statements starting with `IDENTIFIER`:**
   - `IDENTIFIER IDENTIFIER` → Struct variable declaration (`Item laptop;`)
   - `IDENTIFIER "("` → Standalone function call (`printDivider();`)
   - Anything else (`=`, `+=`, `-=`, `++`, `--`, `[`, `.`) → `AssignStmt` (`x = 5;`, `grid[r][c] = 0;`, `laptop.id = 101;`)
2. **Primary expressions starting with `IDENTIFIER`:**
   - `IDENTIFIER "("` → `FuncCall` (`addBonus(marks, BONUS)`)
   - Otherwise → variable `IDENTIFIER`

Because every `if` and `else` body is wrapped in `{ ... }`, Citu is completely free of the classic dangling-`else` ambiguity.

---

### B.6 Context-Sensitive Rules Checked in Semantic Analysis (Phase 4)

- **Scope & Redeclaration:** Identifiers must be declared before use; redeclaring a name in the same `{}` scope is an error, while inner scopes may shadow outer scopes.
- **`auto` Inference & `const` Immutability:** `auto` infers its type from its initializer expression (cannot be `void`). `const` variables cannot be reassigned, incremented/decremented, or passed to `input()`.
- **Multidimensional Array Verification:** The number of `[Expr]` indices in `ArrayDimsAccess` must equal the number of dimensions in `ArrayDimsDecl`, every index must have type `int`, and constant indices are checked against `[0, dim - 1]`.
- **Type Checking:** Conditions in `if`, `while`, and `for` must evaluate to `bool`. Arithmetic allows implicit widening from `int` to `float` and `char` to `int`. Modulo (`%`) requires `int` operands.
- **Control-Flow Context:** `break` is only valid inside a loop or `switch`; `continue` is only valid inside a loop.
- **Entry Point:** Every complete program must define `int main()`.

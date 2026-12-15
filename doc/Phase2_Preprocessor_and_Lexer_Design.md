# Citu Compiler — Phase 2 Preprocessor & Lexical Analyzer Design

> **Navigation:** [Master Spec](Citu_Compiler_Specification.md) · [Code Examples](Code_Examples.md) · [Language Grammar](Language_Grammar.md) · [Language & Compiler Specification](Language_Specification.md) · **Phase 2 Preprocessor & Lexer Design** · [Phase 3 Parser & AST Design](Phase3_Parser_and_AST_Design.md)

| Field | Details |
| :--- | :--- |
| **Phase** | Phase 2: Preprocessor & Lexical Analyzer (DFA Scanner) |
| **Compiler Standard & Flags** | `g++ -std=c++17 -Wall -Wextra -Werror -Wpedantic` |
| **Sanitizers Verified** | `-fsanitize=address,undefined -fno-omit-frame-pointer` |
| **Intermediate Outputs** | `<stem>.prep` (Preprocessed Source), `<stem>.tokens` (Formatted Token Table) |

---

## 1. Module Architecture & Files

Phase 2 transforms raw `.citu` source text into a clean, line-accurate `TokenStream` ready for the Phase 3 Recursive Descent Parser:

```text
MyOwnCompiler/
├── include/
│   ├── common/
│   │   ├── error_reporter.hpp     # ErrorPhase, ErrorSeverity, CompilerError & linked ErrorList
│   │   └── token.hpp              # TokenType, Token, custom KeywordMap (FNV-1a) & TokenStream (LL(2))
│   └── lexer/
│       ├── preprocessor.hpp       # Custom MacroTable (FNV-1a) & Preprocessor declarations
│       └── lexer.hpp              # DFA Lexer scanner & .tokens table formatter
└── src/
    └── lexer/
        ├── preprocessor.cpp       # Comment stripping, #include expansion, #define substitution, #line emission
        └── lexer.cpp              # Longest-match DFA scanner, error recovery & .tokens writer
```

---

## 2. Custom C++ Data Structures (Zero STL Map/Vector Wrappers)

### 2.1 `citu::ErrorList` (`include/common/error_reporter.hpp`)
- Singly-linked list (`head_`, `tail_`) storing `CompilerError` records tagged with `ErrorPhase` (`Preprocessor`, `Lexer`, `Parser`, `Semantic`), `ErrorSeverity` (`Error`, `Warning`), `file`, `line`, `column`, and `message`.
- Shared by reference across all compiler phases so multiple diagnostics accumulate without stopping on the first failure.

### 2.2 `citu::KeywordMap` (`include/common/token.hpp`)
- Custom **64-bucket separate-chaining hash table** using **FNV-1a 32-bit hashing** (`hash = (hash ^ c) * 16777619u`) and fast power-of-two bitmasking (`hash & 63`).
- Classifies any identifier-shaped lexeme in $O(1)$ average time into:
  - 22 language keywords (`int`, `float`, `char`, `bool`, `string`, `void`, `const`, `static`, `auto`, `if`, `else`, `switch`, `case`, `default`, `for`, `while`, `break`, `continue`, `return`, `struct`, `print`, `input`)
  - 2 boolean literals (`true`, `false` → `BOOL_LIT`)
  - 3 word-operator aliases (`and` → `OP_AND`, `or` → `OP_OR`, `not` → `OP_NOT`)
  - 2 reserved unsupported keywords (`class`, `do` → `TOKEN_RESERVED`)
  - Otherwise `IDENTIFIER`

### 2.3 `citu::MacroTable` (`include/lexer/preprocessor.hpp`)
- Custom **64-bucket FNV-1a separate-chaining hash table** mapping `#define` macro names to replacement strings with full RAII cleanup and deep copy support.

### 2.4 `citu::TokenStream` (`include/common/token.hpp`)
- **Hybrid doubly-linked list + dynamically growing index buffer (`Node** indexBuffer_`)** with an internal read cursor (`cursor_`).
- Provides the exact Phase 3 parser contract:
  - `peek()` ($O(1)$ LL(1) lookahead) and `peekNext()` ($O(1)$ LL(2) lookahead)
  - `advance()`, `previous()`, `match(TokenType)`, `expect(TokenType, errors, msg)`
  - `isAtEnd()`, `reset()`, `cursor()`, `operator[](size_t)`

---

## 3. Preprocessor Design (`Preprocessor`)

`Preprocessor::processFile()` / `processString()` prepares raw source text in two passes while guaranteeing **zero line-number drift**:

1. **String-Aware Comment Stripping (`stripComments`):**
   - Normalizes `\r\n` to `\n`.
   - Copies `"..."` and `'...'` literals verbatim (respecting `\"` and `\'`) so `//` or `/*` inside strings are never treated as comments.
   - Removes `// ...` up to `\n` while preserving the newline.
   - Removes `/* ... */` while emitting a `\n` for **every newline inside the comment block** so every subsequent line stays on its exact original line number. Logs an error at `(startLine, startCol)` if EOF is reached before `*/`.
2. **Directive Processing & Macro Expansion (`processSourceInternal`):**
   - Emits `#line 1 "<displayFile>"` at the start of every file.
   - **`#include "file.citu"`:**
     - Maintains `activeStack_` (custom linked stack) to detect **circular `#include` cycles** (`A -> B -> A`) and enforces `MAX_INCLUDE_DEPTH = 32`.
     - Maintains `includedOnce_` as a built-in include guard preventing duplicate header inclusion.
     - Recursively preprocesses the included file (wrapped in `#line 1 "file.citu"`), then emits `#line <nextLine> "<parentFile>"` to restore the caller's exact coordinates.
   - **`#define NAME VALUE`:**
     - Validates identifier syntax, stores `(NAME, VALUE)` in `MacroTable`, and outputs a blank `\n` to preserve line numbers.
   - **Whole-Word Macro Substitution (`expandMacrosInLine`):**
     - Scans outside string/char literals and replaces only exact whole-word `[A-Za-z_][A-Za-z0-9_]*` matches (so `#define MAX 100` expands `MAX` without corrupting `MAX_VAL`), bounded by `MAX_MACRO_EXPANSION_DEPTH = 16`.

---

## 4. Lexical Analyzer Design (`Lexer`)

`Lexer::tokenize()` implements a **Deterministic Finite Automaton (DFA)** scanner with longest-match disambiguation:

1. **Transparent `#line` Directive Tracking (`tryConsumeLineDirective`):**
   - Recognizes `#line N "filename"` at line start (`atLineStart_`), updates `currentFile_`, `line_`, and `col_ = 1`, and emits **no tokens**.
2. **Explicit `TOKEN_NEWLINE` Emission & Blank-Line Collapsing:**
   - Citu enforces **one statement per line**. Whenever `\n` is scanned, `TOKEN_NEWLINE` is emitted **only if `hasTokensOnLine_ == true`**. Blank lines and comment-only lines collapse automatically without generating consecutive `NEWLINE` tokens.
3. **Identifiers, Keywords & Word-Alias Unification (`scanIdentifierOrKeyword`):**
   - Queries `KeywordMap::classifyIdentifier()`. Because `and`/`&&`, `or`/`||`, and `not`/`!` emit identical `TokenType` values (`OP_AND`, `OP_OR`, `OP_NOT`), downstream phases require zero special-case code for word aliases.
4. **Strict Number Validation (`scanNumber`):**
   - Recognizes valid integers (`0`, `42`) and floats (`3.14`, `0.17`).
   - Actively catches and reports malformed numeric literals: leading zeros (`05`), missing fractional digits (`3.`), leading dot (`.5`), multiple decimal points (`12.34.56`), and digits glued to letters (`99var`).
5. **String & Character Literals (`scanStringLiteral`, `scanCharLiteral`):**
   - Validates supported escape sequences (`\n`, `\t`, `\r`, `\0`, `\\`, `\'`, `\"`).
   - Rejects unterminated string literals (stopping cleanly at `\n`), empty `''`, multi-character `'abc'`, and invalid escapes (`'\q'`).
6. **Longest-Match Operators & Punctuation:**
   - Uses single-character lookahead (`peekNext()`) to disambiguate `=` vs `==`, `!` vs `!=`, `<` vs `<=`, `>` vs `>=`, `+` vs `++` vs `+=`, `-` vs `--` vs `-=`, `&&`, and `||`.
   - Rejects single `&`, single `|`, and illegal characters (`@`, `$`, `?`).
7. **Error Recovery (`skipLineOnError`):**
   - On any lexical error, records the exact `file:line:col` diagnostic in `ErrorList`, skips to the end of the current line, and resumes scanning cleanly on the next line. Always terminates the stream with `TOKEN_EOF`.

---

## 5. Intermediate Output Formats (`.prep` & `.tokens`)

### Preprocessed Source (`<stem>.prep`)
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

### Token Table (`<stem>.tokens`)
```text
# Citu token stream - program.citu
# total tokens: 67  (0 errors)
#
# ---- file: io.citu ----
2:1     | KW_VOID      | void
2:6     | IDENTIFIER   | printLine
...
# ---- file: program.citu ----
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
```

---

## 6. CLI Usage & Verification

```bash
# Preprocess only (emits <stem>.prep)
./cituc examples/01_grade_calculator.citu --prep-only

# Emit and inspect tokens
./cituc examples/01_grade_calculator.citu --emit-prep --emit-tokens --print-tokens
```

Phase 2 is verified by **55 / 55 automated QA/QC checks** (including spec line/column drift audit, golden integration tests across all 3 sample programs, multidimensional array tokenization, operator/word-alias equivalence, circular `#include` protection, fault-injection recovery, and AddressSanitizer + UBSan leak checks).

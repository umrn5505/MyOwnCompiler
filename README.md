# MyOwnCompiler: The Citu Compiler

A compiler for **Citu**, a small procedural language based on C/C++, written in **C++17** for our Compiler Construction course (Semester 7).

Citu keeps the familiar C-style syntax but adds a few strict rules that make it easier to parse and harder to misuse:

- **One statement per line.** A statement-ending `;` must be followed by a newline.
- **One variable per declaration.** `int x, y;` is not allowed.
- **Braces everywhere.** Every function, `struct`, `if` / `else if` / `else`, loop, `switch`, `case`, and `default` needs `{ }`.
- **No OOP.** No `class`, no inheritance, and no `do-while`.
- The language does include `const`, `static`, `auto`, `struct`, multidimensional arrays, `switch`, word operators (`and`, `or`, `not`), the built-in `print` / `input`, and `#include` / `#define`.

```c
#include "io.citu"
#define PASS_MARK 50

int main() {
    int marks = 0;
    input(marks);
    if (marks >= PASS_MARK) {
        print("Passed with ", marks);
    } else {
        print("Failed");
    }
    return 0;
}
```

## Current Status: Phase 2 Complete (Preprocessor & Lexical Analyzer)

We have completed **Phase 1 (Specification & Design)** and **Phase 2 (Preprocessor & Lexical Analyzer)**:

- **[doc/Citu_Compiler_Specification.md](doc/Citu_Compiler_Specification.md)** — Complete all-in-one master specification.
- **[doc/Code_Examples.md](doc/Code_Examples.md)** & **[doc/examples/](doc/examples/)** — Three sample Citu programs (`01_grade_calculator.citu`, `02_matrix_sensor_stats.citu`, `03_inventory_struct.citu`) and the `io.citu` helper module.
- **[doc/Language_Grammar.md](doc/Language_Grammar.md)** — Lexical rules, token regular expressions, syntax rules, and Context-Free Grammar in EBNF.
- **[doc/Language_Specification.md](doc/Language_Specification.md)** — 8-phase compiler roadmap, custom C++ data structures, and intermediate file formats (`.prep` through `.exe`).

## Quick Start (Build & Run Phase 2)

```bash
# Build the Citu compiler CLI (./citu)
make build

# Run the compiler on a .citu file (generates <stem>.prep and <stem>.tokens)
./citu examples/01_grade_calculator.citu

# Or preprocess and tokenize all 3 sample programs at once
make examples
```

## Roadmap

| Phase | Component | Status |
|---|---|---|
| 1 | Language specification & architecture design | ✅ Complete |
| 2 | Preprocessor + Lexical Analyzer (`.prep` & `.tokens`) | 🟢 Complete |
| 3 | Syntax Analyzer (Parse Tree + AST) | ⏳ Next phase |
| 4 | Semantic Analyzer + Scoped Symbol Table | ⏳ Planned |
| 5 | Intermediate Code Generator (Three-Address Code) | ⏳ Planned |
| 6 | Machine-Independent Optimizer | ⏳ Planned |
| 7 | Hardware Optimizer + Target Code Generator (ARM) | ⏳ Planned |
| 8 | Linker | ⏳ Planned |

## Compiler Pipeline

```text
program.citu
   │  Preprocessor        -> program.prep               [Implemented in Phase 2]
   │  Lexer               -> program.tokens             [Implemented in Phase 2]
   │  Parser              -> program.parsetree, .ast    [Planned: Phase 3]
   │  Semantic Analyzer   -> program.symtab             [Planned: Phase 4]
   │  IR Generator        -> program.ir                 [Planned: Phase 5]
   │  IR Optimizer        -> program.opt.ir             [Planned: Phase 6]
   │  Code Generator      -> program.opt.s, program.o   [Planned: Phase 7]
   ▼  Linker (+ libcitu)  -> program.exe                [Planned: Phase 8]
```

## Repository Structure

```text
MyOwnCompiler/
├── README.md                              project overview (this file)
├── Makefile                               build, examples, test, and clean targets
├── include/
│   ├── error_reporter.hpp                 CompilerError & custom ErrorList diagnostic collector
│   ├── token.hpp                          TokenType, Token, custom KeywordMap & TokenStream
│   ├── preprocessor.hpp                   Preprocessor & custom MacroTable declarations
│   └── lexer.hpp                          Lexer (DFA scanner) & .tokens table formatter
├── src/
│   ├── preprocessor.cpp                   comment stripping, #include, #define, #line emission
│   ├── lexer.cpp                          longest-match tokenizer & .tokens file writer
│   └── main.cpp                           Phase 2 CLI driver
├── examples/
│   ├── io.citu                            helper module prototypes
│   ├── 01_grade_calculator.citu           Example 1: Student Grade Analyzer (+ .prep & .tokens)
│   ├── 02_matrix_sensor_stats.citu        Example 2: 2D Matrix Sensor Filter (+ .prep & .tokens)
│   └── 03_inventory_struct.citu           Example 3: Struct Inventory System (+ .prep & .tokens)
├── tests/        (.gitkeep)               test suite directory
└── doc/
    ├── Citu_Compiler_Specification.md     master specification (all-in-one)
    ├── Code_Examples.md                   walkthrough of the 3 sample Citu programs
    ├── Language_Grammar.md                lexical rules, token regexes & EBNF grammar
    ├── Language_Specification.md          roadmap, C++ data structures & file formats
    └── examples/                          reference copy of the 3 sample Citu programs
```

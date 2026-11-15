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

## Current Status: Phase 1 (Documentation & Architecture Design)

Phase 1 is design only, so there is **no compiler source code yet**. The `doc/` folder provides both the single all-in-one master specification document and a modular breakdown by topic:

- **[doc/Citu_Compiler_Specification.md](doc/Citu_Compiler_Specification.md)** — Complete all-in-one Phase 1 master specification.
- **[doc/Code_Examples.md](doc/Code_Examples.md)** & **[doc/examples/](doc/examples/)** — Three sample Citu programs (`01_grade_calculator.citu`, `02_matrix_sensor_stats.citu`, `03_inventory_struct.citu`) and the `io.citu` helper module.
- **[doc/Language_Grammar.md](doc/Language_Grammar.md)** — Lexical rules, token regular expressions, syntax rules, and Context-Free Grammar in EBNF.
- **[doc/Language_Specification.md](doc/Language_Specification.md)** — 8-phase compiler roadmap, planned C++ data structures, and intermediate file formats (`.prep` through `.exe`).

## Roadmap

| Phase | Component | Status |
|---|---|---|
| 1 | Language specification & architecture design | 🟢 Current phase |
| 2 | Preprocessor + Lexical Analyzer | ⏳ Planned |
| 3 | Syntax Analyzer (Parse Tree + AST) | ⏳ Planned |
| 4 | Semantic Analyzer + Scoped Symbol Table | ⏳ Planned |
| 5 | Intermediate Code Generator (Three-Address Code) | ⏳ Planned |
| 6 | Machine-Independent Optimizer | ⏳ Planned |
| 7 | Hardware Optimizer + Target Code Generator (ARM) | ⏳ Planned |
| 8 | Linker | ⏳ Planned |

## Compiler Pipeline (planned)

```text
program.citu
   │  Preprocessor        -> program.prep
   │  Lexer               -> program.tokens
   │  Parser              -> program.parsetree, program.ast
   │  Semantic Analyzer   -> program.symtab
   │  IR Generator        -> program.ir
   │  IR Optimizer        -> program.opt.ir
   │  Code Generator      -> program.opt.s, program.o
   ▼  Linker (+ libcitu)  -> program.exe
```

## Repository Structure

```text
MyOwnCompiler/
├── README.md                              project overview (this file)
├── doc/
│   ├── Citu_Compiler_Specification.md     Phase 1 master specification (all-in-one)
│   ├── Code_Examples.md                   walkthrough of the 3 sample Citu programs
│   ├── Language_Grammar.md                lexical rules, token regexes & EBNF grammar
│   ├── Language_Specification.md          roadmap, C++ data structures & file formats
│   └── examples/
│       ├── io.citu                        helper module prototypes
│       ├── 01_grade_calculator.citu       Example 1: Student Grade Analyzer
│       ├── 02_matrix_sensor_stats.citu    Example 2: 2D Matrix Sensor Filter
│       └── 03_inventory_struct.citu       Example 3: Struct Inventory System
├── src/          (.gitkeep)               compiler source files (.cpp), from Phase 2 on
├── include/      (.gitkeep)               compiler header files (.hpp), from Phase 2 on
├── examples/     (.gitkeep)               workspace examples folder
└── tests/        (.gitkeep)               test inputs and expected outputs per phase
```

The `src/`, `include/`, `examples/`, and `tests/` folders only hold a `.gitkeep` file for now. They show the planned layout and will be filled in starting from Phase 2.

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

## Current Status: Phase 7 Complete (Apple Silicon ARM64 Code Generator & Peephole Optimizer)

We have completed **Phase 1 (Specification & Design)**, **Phase 2 (Preprocessor & Lexical Analyzer)**, **Phase 3 (Syntax Analyzer / Recursive Descent Parser)**, **Phase 4 (Semantic Analyzer & Scoped Symbol Table)**, **Phase 5 (Intermediate Code Generator & Direct CFG)**, **Phase 6 (Machine-Independent IR Optimizer)**, and **Phase 7 (Apple Silicon ARM64 Code Generator & Hardware Peephole Optimizer)**:

- **[doc/Citu_Compiler_Specification.md](doc/Citu_Compiler_Specification.md)** — Complete all-in-one master specification.
- **[doc/Code_Examples.md](doc/Code_Examples.md)** & **[doc/examples/](doc/examples/)** — Three sample Citu programs (`01_grade_calculator.citu`, `02_matrix_sensor_stats.citu`, `03_inventory_struct.citu`) and the `io.citu` helper module.
- **[doc/Language_Grammar.md](doc/Language_Grammar.md)** — Lexical rules, token regular expressions, syntax rules, and Context-Free Grammar in EBNF.
- **[doc/Language_Specification.md](doc/Language_Specification.md)** — 8-phase compiler roadmap, custom C++ data structures, and intermediate file formats (`.prep` through `.exe`).
- **[doc/Phase3_Parser_and_AST_Design.md](doc/Phase3_Parser_and_AST_Design.md)** — Phase 3 modular architecture, Recursive Descent Parser rules, custom `NodeList<T>` & `ASTVisitor` forward-pass design, and `.parsetree` / `.ast` formats.
- **[doc/Phase4_Semantic_Analyzer_Design.md](doc/Phase4_Semantic_Analyzer_Design.md)** — Phase 4 custom `ScopeTable` / `SymbolTable`, type checking, `auto` inference, multidimensional array & struct validation, `const` immutability, control-flow checks, and `.symtab` emitter.
- **[doc/Phase5_IR_and_CFG_Design.md](doc/Phase5_IR_and_CFG_Design.md)** — Phase 5 Direct CFG generation (`Quadruple`, `BasicBlock`, `CFG`, `IRProgram`), branching/loop/short-circuit wiring, multidimensional array & struct offset lowering, and `.ir` serializer.
- **[doc/Phase6_IR_Optimizer_Design.md](doc/Phase6_IR_Optimizer_Design.md)** — Phase 6 Machine-Independent IR Optimizer (local folding/propagation/strength reduction, custom `BitVector` CFG liveness & dominator analysis, global DCE, constant branch folding, unreachable block pruning, Loop-Invariant Code Motion with `PREHEADER` hoisting, and `.opt.ir` output).
- **[doc/Phase7_ARM64_CodeGen_Design.md](doc/Phase7_ARM64_CodeGen_Design.md)** — Phase 7 Apple Silicon AArch64 Code Generator (`RegisterDescriptor`, `AddressDescriptor`, Linear Scan + spilling, 16-byte Mach-O stack frames, scaled `lsl #2` array addressing, macOS `_printf`/`_scanf` ABI, hardware peephole optimizer, and `.s` emitter).

## Quick Start (Build, Compile & Run Natively on Apple Silicon)

```bash
# Build the Citu compiler CLI (./citu)
make build

# Run the full Phase 1-7 pipeline (emits .prep through .s)
./citu examples/01_grade_calculator.citu --emit-all

# Assemble and run the generated ARM64 assembly natively on macOS Apple Silicon!
clang examples/01_grade_calculator.s -o grade_calc.out
./grade_calc.out

# Emit or inspect only the AArch64 assembly
./citu examples/02_matrix_sensor_stats.citu --emit-asm --print-asm

# Run the pipeline across all 3 sample programs at once
make examples
```

## Roadmap

| Phase | Component | Status |
|---|---|---|
| 1 | Language specification & architecture design | ✅ Complete |
| 2 | Preprocessor + Lexical Analyzer (`.prep` & `.tokens`) | ✅ Complete |
| 3 | Syntax Analyzer / Parser (`.parsetree` & `.ast`) | ✅ Complete |
| 4 | Semantic Analyzer + Scoped Symbol Table (`.symtab`) | ✅ Complete |
| 5 | Intermediate Code Generator (Direct CFG + Three-Address Code `.ir`) | ✅ Complete |
| 6 | Machine-Independent Optimizer (`.opt.ir`) | ✅ Complete |
| 7 | Hardware Optimizer + Apple Silicon ARM64 Code Generator (`.s`) | 🟢 Complete |
| 8 | Linker & Native Executable Driver (`.exe` / `.out`) | ⏳ Next phase |

## Compiler Pipeline

```text
program.citu
   │  Preprocessor        -> program.prep               [Implemented: Phase 2]
   │  Lexer               -> program.tokens             [Implemented: Phase 2]
   │  Parser              -> program.parsetree, .ast    [Implemented: Phase 3]
   │  Semantic Analyzer   -> program.symtab             [Implemented: Phase 4]
   │  IR Generator (CFG)  -> program.ir                 [Implemented: Phase 5]
   │  IR Optimizer        -> program.opt.ir             [Implemented: Phase 6]
   │  ARM64 CodeGen + Opt -> program.s                  [Implemented: Phase 7]
   ▼  Linker (+ libcitu)  -> program.out                [Planned: Phase 8]
```

## Repository Structure

```text
MyOwnCompiler/
├── README.md                              project overview (this file)
├── Makefile                               build, examples, test, qa, and clean targets
├── include/
│   ├── common/
│   │   ├── error_reporter.hpp             CompilerError & custom ErrorList diagnostic collector
│   │   ├── token.hpp                      TokenType, Token, custom KeywordMap & TokenStream
│   │   └── node_list.hpp                  custom templated dynamic array NodeList<T>
│   ├── lexer/
│   │   ├── preprocessor.hpp               Preprocessor & custom MacroTable declarations
│   │   └── lexer.hpp                      Lexer (DFA scanner) & .tokens table formatter
│   ├── parser/
│   │   ├── parse_tree.hpp                 Concrete ParseTreeNode & .parsetree serializer
│   │   ├── ast.hpp                        Polymorphic ASTNode hierarchy & ASTVisitor interface
│   │   └── parser.hpp                     Recursive Descent Parser & ParseResult
│   ├── semantic/
│   │   ├── symbol_table.hpp               SymbolEntry, custom ScopeTable & SymbolTable (.symtab)
│   │   └── semantic_analyzer.hpp          SemanticAnalyzer (ASTVisitor) declarations
│   ├── ir/
│   │   ├── tac.hpp                        Quadruple (Three-Address Code instruction) & formatter
│   │   ├── basic_block.hpp                BasicBlock with predecessors/successors CFG edges
│   │   ├── cfg.hpp                        Function CFG, IRProgram & .ir / .opt.ir serializer
│   │   └── ir_generator.hpp               Direct CFG IRGenerator (ASTVisitor) declarations
│   ├── optimizer/
│   │   ├── local_optimizer.hpp            LocalOptimizer & custom LocalBindingTable
│   │   ├── data_flow.hpp                  Custom BitVector, LivenessInfo, DominatorInfo & NaturalLoop
│   │   ├── global_optimizer.hpp           GlobalOptimizer (liveness DCE, branch folding, LICM)
│   │   └── ir_optimizer.hpp               IROptimizer pass manager & OptStats
│   └── codegen/
│       ├── register_allocator.hpp         RegisterDescriptor, AddressDescriptor, Linear Scan & StackFrameLayout
│       └── arm64_emitter.hpp              ARM64Insn, PeepholeStats & Apple Silicon AArch64 Emitter
├── src/
│   ├── lexer/
│   │   ├── preprocessor.cpp               comment stripping, #include, #define, #line emission
│   │   └── lexer.cpp                      longest-match tokenizer & .tokens file writer
│   ├── parser/
│   │   ├── parse_tree.cpp                 concrete syntax tree formatting & .parsetree writer
│   │   ├── ast.cpp                        ASTPrintVisitor & .ast file writer
│   │   └── parser.cpp                     recursive descent parser & panic-mode error recovery
│   ├── semantic/
│   │   ├── symbol_table.cpp               custom FNV-1a hash scopes, offsets & .symtab writer
│   │   └── semantic_analyzer.cpp          type checking, auto, arrays, structs, const, control flow
│   ├── ir/
│   │   └── ir_generator.cpp               direct CFG wiring, short-circuit, array/struct/call lowering
│   ├── optimizer/
│   │   ├── local_optimizer.cpp            intra-block folding, propagation, algebraic & strength reduction
│   │   ├── data_flow.cpp                  BitVector, CFG liveness IN/OUT, dominators & natural loops
│   │   ├── global_optimizer.cpp           liveness DCE, constant branch folding, pruning & LICM
│   │   └── ir_optimizer.cpp               machine-independent fixed-point pass orchestration
│   ├── codegen/
│   │   ├── register_allocator.cpp         AArch64 Linear Scan, spilling & 16-byte Mach-O frame layout
│   │   └── arm64_emitter.cpp              AArch64 selection, lsl #2 arrays, macOS _printf/_scanf & peephole
│   └── main.cpp                           unified CLI driver (--emit-prep/.../opt-ir/asm/all)
├── examples/
│   ├── io.citu                            helper module prototypes
│   ├── 01_grade_calculator.citu           Example 1 (+ .prep through .s)
│   ├── 02_matrix_sensor_stats.citu        Example 2 (+ .prep through .s)
│   └── 03_inventory_struct.citu           Example 3 (+ .prep through .s)
├── tests/        (.gitkeep)               test suite directory
└── doc/
    ├── Citu_Compiler_Specification.md     master specification (all-in-one)
    ├── Code_Examples.md                   walkthrough of the 3 sample Citu programs
    ├── Language_Grammar.md                lexical rules, token regexes & EBNF grammar
    ├── Language_Specification.md          roadmap, C++ data structures & file formats
    ├── Phase3_Parser_and_AST_Design.md    Phase 3 Parser, ParseTree & forward-pass AST design
    ├── Phase4_Semantic_Analyzer_Design.md Phase 4 Semantic Analyzer, SymbolTable & .symtab design
    ├── Phase5_IR_and_CFG_Design.md        Phase 5 Direct CFG, TAC lowering & .ir design
    ├── Phase6_IR_Optimizer_Design.md      Phase 6 Machine-Independent IR Optimizer & .opt.ir design
    ├── Phase7_ARM64_CodeGen_Design.md     Phase 7 Apple Silicon ARM64 CodeGen, Peephole & .s design
    └── examples/                          reference copy of the 3 sample Citu programs
```

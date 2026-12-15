# MyOwnCompiler: The Citu Compiler (`cituc`)

A complete 8-phase compiler for **Citu**, a small procedural language based on C/C++, written from scratch in **C++17** targeting **macOS Apple Silicon (AArch64 / Mach-O)** for our Compiler Construction course (Semester 7).

Citu keeps the familiar C-style syntax but adds a few strict rules that make it easier to parse and harder to misuse:

- **One statement per line.** A statement-ending `;` must be followed by a newline.
- **One variable per declaration.** `int x, y;` is not allowed.
- **Braces everywhere.** Every function, `struct`, `if` / `else if` / `else`, loop, `switch`, `case`, and `default` needs `{ }`.
- **No OOP.** No `class`, no inheritance, and no `do-while`.
- The language includes `const`, `static`, `auto`, `struct`, multidimensional arrays, `switch`, word operators (`and`, `or`, `not`), built-in `print` / `input`, and `#include` / `#define`.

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

## Current Status: All 8 Phases Complete (`cituc` — Native Apple Silicon Compiler)

All eight compiler phases—from Preprocessor and Lexer through Direct CFG IR, Machine-Independent Optimizer, Apple Silicon ARM64 Code Generator, Mach-O Linker, Binary Layout Itemizer, and Opt-In Local AI Logic Optimizer (`-ai`)—are implemented and verified end-to-end:

- **[EVALUATION_README.md](EVALUATION_README.md)** — Complete step-by-step evaluator walkthrough, architecture guide, and live presentation demo script.
- **[doc/Citu_Compiler_Specification.md](doc/Citu_Compiler_Specification.md)** — Complete all-in-one master specification.
- **[doc/Code_Examples.md](doc/Code_Examples.md)** & **[doc/examples/](doc/examples/)** — Three golden Citu programs (`01_grade_calculator.citu`, `02_matrix_sensor_stats.citu`, `03_inventory_struct.citu`) and the `io.citu` helper module.
- **[doc/Language_Grammar.md](doc/Language_Grammar.md)** — Lexical rules, token regular expressions, syntax rules, and Context-Free Grammar in EBNF.
- **[doc/Language_Specification.md](doc/Language_Specification.md)** — 8-phase compiler roadmap, custom C++ data structures, and intermediate file formats (`.prep` through `.exe`).
- **[doc/Phase2_Preprocessor_and_Lexer_Design.md](doc/Phase2_Preprocessor_and_Lexer_Design.md)** — Phase 2 Preprocessor (`MacroTable`, `#include` cycle guard, `#line` tracking), DFA Lexer (`KeywordMap`, `TokenStream` LL(2)), error recovery, and `.prep` / `.tokens` formats.
- **[doc/Phase3_Parser_and_AST_Design.md](doc/Phase3_Parser_and_AST_Design.md)** — Phase 3 modular architecture, Recursive Descent Parser rules, custom `NodeList<T>` & `ASTVisitor` forward-pass design, and `.parsetree` / `.ast` formats.
- **[doc/Phase4_Semantic_Analyzer_Design.md](doc/Phase4_Semantic_Analyzer_Design.md)** — Phase 4 custom `ScopeTable` / `SymbolTable`, type checking, `auto` inference, multidimensional array & struct validation, `const` immutability, control-flow checks, and `.symtab` emitter.
- **[doc/Phase5_IR_and_CFG_Design.md](doc/Phase5_IR_and_CFG_Design.md)** — Phase 5 Direct CFG generation (`Quadruple`, `BasicBlock`, `CFG`, `IRProgram`), branching/loop/short-circuit wiring, multidimensional array & struct offset lowering, and `.ir` serializer.
- **[doc/Phase6_IR_Optimizer_Design.md](doc/Phase6_IR_Optimizer_Design.md)** — Phase 6 Machine-Independent IR Optimizer (local folding/propagation/strength reduction, custom `BitVector` CFG liveness & dominator analysis, global DCE, constant branch folding, unreachable block pruning, Loop-Invariant Code Motion with `PREHEADER` hoisting, and `.opt.ir` output).
- **[doc/Phase7_ARM64_CodeGen_Design.md](doc/Phase7_ARM64_CodeGen_Design.md)** — Phase 7 Apple Silicon AArch64 Code Generator (`RegisterDescriptor`, `AddressDescriptor`, Linear Scan + spilling, 16-byte Mach-O stack frames, scaled `lsl #2` array addressing, macOS `_printf`/`_scanf` ABI, hardware peephole optimizer, and `.s` emitter).
- **[doc/Phase8_Linker_CLI_and_AI_Design.md](doc/Phase8_Linker_CLI_and_AI_Design.md)** — Phase 8 CLI driver (`cituc`), Assembly/Binary Layout Itemizer (`--itemize`), Mach-O Assembler & Linker (`.s` → `.o` → `.linkmap` → executable), and Opt-In Local AI Logic Optimizer (`-ai`).

## Quick Start (Build, Compile & Run Natively on Apple Silicon)

```bash
# 1. Build the Citu compiler CLI (./cituc and ./citu compatibility alias)
make build

# 2. Compile a Citu program directly into a native Apple Silicon executable and run it
./cituc examples/01_grade_calculator.citu -o grade_calc.exe
./grade_calc.exe

# 3. Compile with full stats and assembly/binary layout itemization (.layout.txt)
./cituc examples/02_matrix_sensor_stats.citu -O2 --itemize --stats -o sensor_stats.exe
./sensor_stats.exe

# 4. Emit every intermediate artifact (.prep through .linkmap + .out) across all 3 examples
make examples
```

## CLI Flag Reference (`cituc`)

| Flag | Description |
| :--- | :--- |
| `-o <file>` | Set output file path (default `<stem>.out`; supports custom names like `-o app.exe`). |
| `-O0` | Disable IR and hardware optimizations (direct unoptimized lowering). |
| `-O1` | Enable Phase 6 machine-independent CFG optimizations only. |
| `-O2` | *(Default)* Enable Phase 6 IR optimizations + Phase 7 ARM64 hardware peephole passes. |
| `-S` | Stop after Phase 7 and emit Apple Silicon ARM64 assembly (`.s`). |
| `-c` | Stop after assembling and emit a Mach-O relocatable object file (`.o`). |
| `--emit-all` | Emit every stage artifact (`.prep`, `.tokens`, `.parsetree`, `.ast`, `.symtab`, `.ir`, `.opt.ir`, `.s`, `.o`, `.linkmap`, and executable). |
| `--emit-prep` / `--emit-tokens` / `--emit-parsetree` / `--emit-ast` / `--emit-symtab` / `--emit-ir` / `--emit-opt-ir` / `--emit-asm` / `--emit-linkmap` | Emit specific intermediate stage files on demand. |
| `--print-tokens` / `--print-ast` / `--print-symtab` / `--print-ir` / `--print-opt-ir` / `--print-asm` | Print the requested stage output directly to `stdout`. |
| `--itemize` | Emit `<stem>.layout.txt` with ARM64 instruction categories, Mach-O section sizes, and symbol inventory. |
| `--stats` | Print per-stage compile timings (ms), IR quadruple delta, ARM64 counts, and output byte size. |
| `-ai` | **Opt-in** local AI logic optimizer on IR/assembly (disabled by default; never alters `<input>.citu`). |
| `--ai-model <name>` | Override the local Ollama model used by `-ai` (default `qwen2.5-coder:3b`; also supports `qwen2.5-coder:1.5b`, `qwen3:1.7b`). |
| `-v` / `--verbose` | Print stage-by-stage progress and assembler/linker commands. |
| `-h` / `--help` / `--version` | Show CLI usage or compiler version information. |

### Optional: Setting Up the Local AI Optimizer (`-ai`)

Standard flags (`-O0`, `-O1`, `-O2`) strictly preserve intentional code (such as explicit spin loops). When you explicitly opt in with `-ai`, `cituc` sends the CFG IR to a lightweight local Ollama coding model, verifies semantic & I/O safety, writes separate non-destructive artifacts (`.ai.ir`, `.ai.s`, `.ai.report.txt`), and falls back gracefully to deterministic `-O2` if Ollama is offline.

```bash
# Install Ollama (if not already installed) and pull the default local coding model:
./scripts/setup_ai_model.sh                      # pulls qwen2.5-coder:3b (~1.9 GB, default)
./scripts/setup_ai_model.sh qwen2.5-coder:1.5b   # ultra-lightweight alternative (~986 MB)

# Compile with opt-in AI optimization (original .citu file is never modified):
./cituc program.citu -ai --stats -o program.exe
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
| 7 | Hardware Optimizer + Apple Silicon ARM64 Code Generator (`.s`) | ✅ Complete |
| 8 | Mach-O Assembler & Linker, CLI Driver, Binary Itemizer & Opt-In `-ai` Optimizer (`.o`, `.linkmap`, `.layout.txt`, `.out`/`.exe`) | ✅ Complete |

## Compiler Pipeline

```text
program.citu  (strictly read-only)
   │  Preprocessor         -> program.prep               [Implemented: Phase 2]
   │  Lexer                -> program.tokens             [Implemented: Phase 2]
   │  Parser               -> program.parsetree, .ast    [Implemented: Phase 3]
   │  Semantic Analyzer    -> program.symtab             [Implemented: Phase 4]
   │  IR Generator (CFG)   -> program.ir                 [Implemented: Phase 5]
   │  IR Optimizer (-O1/2) -> program.opt.ir             [Implemented: Phase 6]
   │  Opt-In AI Opt (-ai)  -> program.ai.ir, .ai.report  [Implemented: Phase 8]
   │  ARM64 CodeGen + Opt  -> program.s / .ai.s          [Implemented: Phase 7]
   │  Binary Itemizer      -> program.layout.txt         [Implemented: Phase 8]
   │  Mach-O Assembler     -> program.o                  [Implemented: Phase 8]
   ▼  Mach-O Linker        -> program.out / .exe         [Implemented: Phase 8]
                             + program.linkmap
```

## Repository Structure

```text
MyOwnCompiler/
├── README.md                              project overview, CLI reference & quick start (this file)
├── EVALUATION_README.md                   evaluator presentation guide & step-by-step demo script
├── Makefile                               build (cituc/citu), examples, test, qa (ASan/UBSan), and clean
├── scripts/
│   └── setup_ai_model.sh                  one-command Ollama local coding model setup for `-ai`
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
│   ├── codegen/
│   │   ├── register_allocator.hpp         RegisterDescriptor, AddressDescriptor, Linear Scan & StackFrameLayout
│   │   └── arm64_emitter.hpp              ARM64Insn, PeepholeStats & Apple Silicon AArch64 Emitter
│   ├── cli/
│   │   ├── cli_parser.hpp                 CompilerConfig & CLIParser flag interface for `cituc`
│   │   └── binary_itemizer.hpp            LayoutItem, BinaryLayoutReport & .layout.txt serializer
│   ├── linker/
│   │   ├── object_builder.hpp             ObjectSymbol, RelocationEntry, ObjectFileInfo & Mach-O assembler
│   │   └── linker.hpp                     LinkMap & macOS ARM64 Mach-O executable linker
│   └── ai_opt/
│       └── ai_optimizer.hpp               AIOptMetrics & opt-in local LLM CFG optimizer (`-ai`)
├── src/
│   ├── lexer/                             preprocessor.cpp, lexer.cpp
│   ├── parser/                            parse_tree.cpp, ast.cpp, parser.cpp
│   ├── semantic/                          symbol_table.cpp, semantic_analyzer.cpp
│   ├── ir/                                ir_generator.cpp
│   ├── optimizer/                         local_optimizer.cpp, data_flow.cpp, global_optimizer.cpp, ir_optimizer.cpp
│   ├── codegen/                           register_allocator.cpp, arm64_emitter.cpp
│   ├── cli/                               cli_parser.cpp, binary_itemizer.cpp
│   ├── linker/                            object_builder.cpp, linker.cpp
│   ├── ai_opt/                            ai_optimizer.cpp
│   └── main.cpp                           unified 8-phase `cituc` pipeline driver
├── examples/
│   ├── io.citu                            helper module prototypes
│   ├── 01_grade_calculator.citu           Example 1 (+ .prep through .s & .linkmap)
│   ├── 02_matrix_sensor_stats.citu        Example 2 (+ .prep through .s & .linkmap)
│   └── 03_inventory_struct.citu           Example 3 (+ .prep through .s & .linkmap)
├── tests/        (.gitkeep)               automated QA/QC test suite directory
└── doc/
    ├── Citu_Compiler_Specification.md     master specification (all-in-one)
    ├── Code_Examples.md                   walkthrough of the 3 sample Citu programs
    ├── Language_Grammar.md                lexical rules, token regexes & EBNF grammar
    ├── Language_Specification.md          roadmap, C++ data structures & file formats
    ├── Phase2_Preprocessor_and_Lexer_Design.md Phase 2 Preprocessor, DFA Lexer & .prep/.tokens design
    ├── Phase3_Parser_and_AST_Design.md    Phase 3 Parser, ParseTree & forward-pass AST design
    ├── Phase4_Semantic_Analyzer_Design.md Phase 4 Semantic Analyzer, SymbolTable & .symtab design
    ├── Phase5_IR_and_CFG_Design.md        Phase 5 Direct CFG, TAC lowering & .ir design
    ├── Phase6_IR_Optimizer_Design.md      Phase 6 Machine-Independent IR Optimizer & .opt.ir design
    ├── Phase7_ARM64_CodeGen_Design.md     Phase 7 Apple Silicon ARM64 CodeGen, Peephole & .s design
    ├── Phase8_Linker_CLI_and_AI_Design.md Phase 8 CLI, Layout Itemizer, Linker & Opt-In `-ai` design
    └── examples/                          reference copy of the 3 sample Citu programs
```

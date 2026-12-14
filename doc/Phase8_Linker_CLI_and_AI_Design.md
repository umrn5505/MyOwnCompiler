# Phase 8: Linker, CLI Interface, Binary Itemizer & Opt-In AI Logic Optimizer (`-ai`) Design

This document describes the final compilation stages implemented in **Phase 8** of the **Citu** compiler (`cituc`): the unified command-line interface, the assembly/binary layout itemizer, the Apple Silicon Mach-O assembler and linker, and the opt-in local AI logic optimizer (`-ai`).

---

## 1. Unified CLI Interface (`include/cli/cli_parser.hpp`, `src/cli/cli_parser.cpp`)

The `cituc` driver (also aliased as `citu` for backwards compatibility) replaces ad-hoc argument checks with a structured `CompilerConfig` parsed by `CLIParser::parse()`.

### Supported Flags

| Flag | Default / Behavior | Description |
| :--- | :--- | :--- |
| `<input.citu>` | Required (unless `-h`/`--version`) | Citu source file to compile. |
| `-o <file>` | `<stem>.out` (or `<stem>.s` with `-S`, `<stem>.o` with `-c`) | Sets the output binary or artifact path (supports custom names such as `-o program.exe`). |
| `-O0` | Disabled optimization | Runs Phases 1–5 + Phase 7 directly without IR optimization or hardware peephole passes. |
| `-O1` | Software IR optimization | Enables Phase 6 machine-independent CFG optimizations (folding, propagation, DCE, LICM). |
| `-O2` | **Default** | Enables Phase 6 IR optimization plus Phase 7 ARM64 hardware peephole optimization. |
| `-S` | Stop after CodeGen | Emits Apple Silicon ARM64 assembly (`.s`) and skips assembling/linking. |
| `-c` | Stop after Assembler | Assembles a Mach-O relocatable object file (`.o`) and skips linking. |
| `-ai` | **Strictly OFF by default** | Enables the opt-in local AI logic optimizer on the IR/assembly layer without modifying `<input.citu>`. |
| `--ai-model <name>` | `qwen2.5-coder:3b` | Selects the local Ollama coding model used when `-ai` is active (e.g., `qwen2.5-coder:3b`, `qwen2.5-coder:1.5b`, `qwen3:1.7b`). |
| `--emit-all` | Off | Emits every intermediate artifact from `.prep` through `.linkmap` alongside the executable. |
| `--emit-prep`, `--emit-tokens`, `--emit-parsetree`, `--emit-ast`, `--emit-symtab`, `--emit-ir`, `--emit-opt-ir`, `--emit-asm`, `--emit-linkmap` | Off | Emits individual stage artifacts on demand. |
| `--print-tokens`, `--print-ast`, `--print-symtab`, `--print-ir`, `--print-opt-ir`, `--print-asm` | Off | Prints the requested stage representation directly to `stdout`. |
| `--itemize` | Off | Emits `<stem>.layout.txt` itemizing ARM64 instructions, Mach-O sections, symbols, and binary size. |
| `--stats` | Off | Prints per-stage millisecond timings, IR quadruple delta, ARM64 instruction/peephole counts, and output byte size. |
| `-v`, `--verbose` | Off | Prints stage-by-stage progress and assembler/linker commands. |
| `-h`, `--help`, `--version` | — | Prints CLI usage or compiler version banner and exits `0`. |

---

## 2. Assembly & Binary Layout Itemizer (`include/cli/binary_itemizer.hpp`, `src/cli/binary_itemizer.cpp`)

When `--itemize` (or `--stats` / `-ai`) is requested, `BinaryItemizer::analyze()` inspects the emitted `ARM64Emitter` instruction streams and linked Mach-O binary on disk to build a `BinaryLayoutReport` using custom `NodeList<T>` collections:

- **Instruction Category Breakdown (`LayoutItem`):** Classifies every fixed-width 4-byte AArch64 instruction into:
  - **ALU / Arithmetic & Logic** (`add`, `sub`, `mul`, `sdiv`, `msub`, `mov`, `fadd`, `fmul`, `scvtf`, `cmp`, `cset`, etc.)
  - **Memory (Load / Store / Addr)** (`ldr`, `ldrsw`, `ldrb`, `str`, `strb`, `stp`, `ldp`, `adrp`)
  - **Branches & Control Flow** (`b`, `b.eq`, `b.ne`, `b.lt`, `b.le`, `b.gt`, `b.ge`, `cbz`, `cbnz`, `ret`)
  - **ABI / Function Calls** (`bl`)
- **Mach-O Section Breakdown:** Reports exact byte estimates for `__TEXT,__text`, `__TEXT,__const` (8-byte float literals), `__TEXT,__cstring` (null-terminated strings), and `__DATA,__data` (8-byte persistent static locals), plus the actual on-disk Mach-O binary size.
- **Per-Function & External Symbol Inventory:** Lists instruction count, frame size, and spilled variable count per function (`FunctionLayoutEntry`), along with external runtime imports (`_printf`, `_scanf`).

Output is written to `<stem>.layout.txt`.

---

## 3. Mach-O Object Assembler & Executable Linker (`include/linker/`)

### Object Builder (`object_builder.hpp`, `object_builder.cpp`)
1. Invokes Apple's ARM64 assembler (`as -arch arm64 <file>.s -o <file>.o`) to produce a relocatable Mach-O `.o` object file.
2. Audits the generated symbol table (`nm -n <file>.o`) into custom `NodeList<ObjectSymbol>` records tracking `name`, Mach-O `section` (`__TEXT,__text`, `__DATA,__data`, `UNDEF`), `offset`, `isExternal`, and `isDefined`.
3. Audits ARM64 relocations (`otool -rv <file>.o`) into custom `NodeList<RelocationEntry>` records, normalizing Apple's abbreviated names (`BR26` → `ARM64_RELOC_BRANCH26`, `PAGOF12` → `ARM64_RELOC_PAGEOFF12`, `PAGE21` → `ARM64_RELOC_PAGE21`).

### Executable Linker & LinkMap (`linker.hpp`, `linker.cpp`)
1. Resolves the active macOS SDK path via `xcrun -sdk macosx --show-sdk-path`.
2. Audits every `UNDEF` symbol against macOS `libSystem.tbd` (`_printf`, `_scanf`, etc.) and verifies `_main` is defined.
3. Invokes Apple's Mach-O linker directly:
   ```bash
   ld -arch arm64 -platform_version macos 14.0 14.0 \
      -syslibroot <sdk-path> -lSystem -e _main <file>.o -o <outputFile>
   ```
4. Records resolved local symbols, external runtime bindings, linked libraries, relocation entries, and final executable byte size inside `LinkMap` and serializes `<stem>.linkmap` (emitted with `--emit-linkmap` or `--emit-all`).

The resulting executable runs natively on Apple Silicon macOS regardless of extension (`.out`, `.exe`, or custom path via `-o`).

---

## 4. Opt-In On-Demand AI Logic Optimizer (`-ai`)

### Design Principles
1. **Strict Opt-In Policy:** `-ai` is **disabled by default**. Standard compilation levels (`-O0`, `-O1`, `-O2`) strictly preserve intentional programmer constructs—such as an explicit 5,000-iteration spin/delay loop or unrolled brute-force logic.
2. **Non-Destructive Guarantee:** `AIOptimizer` **never modifies or overwrites** the original `.citu` source file. It operates strictly on the post-Phase-6 CFG IR and writes separate artifacts:
   - `<stem>.ai.ir` — Verified AI-optimized CFG/TAC
   - `<stem>.ai.s` — Apple Silicon ARM64 assembly lowered from `<stem>.ai.ir`
   - `<stem>.ai.out` (or custom `-o <file>`) — Linked native executable
   - `<stem>.ai.report.txt` — Before (`-O2`) vs. After (`-ai`) delta table across CFG blocks, IR quadruples, ARM64 instructions, `__TEXT` code bytes, and binary size
3. **Zero-Dependency Local Inference:** Communicates with a local Ollama server (`http://127.0.0.1:11434/api/generate`, overrideable via `OLLAMA_HOST`) using `temperature: 0.0` and a custom lightweight JSON serializer/field extractor. Supports both direct coder models (`qwen2.5-coder:1.5b`, `qwen2.5-coder:3b`) and reasoning models (`qwen3:1.7b`, automatically stripping `<think>...</think>` blocks and markdown code fences).
4. **Strict Parse & Semantic Safety Gate:** Before accepting any AI-proposed IR, `AIOptimizer::parseCandidateIR()` and `validateCandidateSemantics()` verify:
   - Every line parses cleanly into valid Citu `Quadruple`s and wired `BasicBlock` edges with zero dangling labels.
   - Function count, function names, parameter arities, and return types match the baseline `IRProgram` identically.
   - Persistent `static` variable metadata and load-time initializers are preserved.
   - Observable I/O calls (`__citu_print_*`, `__citu_input_*`, `printLine`, `printDivider`) are never dropped.
5. **Graceful Offline Fallback:** If Ollama is not running, the model is not downloaded, or the candidate IR fails validation, `cituc` logs a non-fatal warning and safely falls back to the deterministic `-O2` IR so compilation always completes cleanly.

### One-Command Local Model Setup (`scripts/setup_ai_model.sh`)
```bash
# Default coding model (~1.9 GB, recommended on Apple Silicon)
./scripts/setup_ai_model.sh

# Ultra-lightweight 1.5B alternative (~986 MB)
./scripts/setup_ai_model.sh qwen2.5-coder:1.5b

# Alternative reasoning model (~1.4 GB)
./scripts/setup_ai_model.sh qwen3:1.7b

# Run the compiler with opt-in AI optimization
./cituc bad_loop.citu -ai --stats -o bad_loop.exe
```

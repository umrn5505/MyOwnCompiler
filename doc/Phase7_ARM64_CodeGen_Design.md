# Phase 7: Apple Silicon (ARM64 / Mach-O) Target Code Generator & Optimizer Design

This document describes the architecture, register allocation strategy, AArch64 instruction selection, macOS Darwin ABI calling conventions, hardware peephole optimizer, and `.s` assembly output implemented in **Phase 7 (Hardware Target Code Generation)** of the Citu compiler.

---

## 1. Target Architecture & macOS Apple Silicon (AArch64 / Mach-O) ABI

Phase 7 lowers the optimized Control Flow Graph (`IRProgram`) from Phase 6 into native **Apple Silicon (macOS AArch64 / Mach-O)** assembly (`.s`) that assembles and links directly with Apple `clang`:

| Register Group | Role in Citu CodeGen |
| :--- | :--- |
| `x0`–`x7` / `d0`–`d7` | Function arguments and return values (`x0` for integers/pointers/booleans/chars, `d0` for `float`). |
| `x9`–`x15` | Allocatable **caller-saved** pool (7 regs), preferred for local temporaries that do not cross `BL` calls. |
| `x16`, `x17` | Dedicated scratch / spill-reload registers (`IP0`, `IP1`) — never allocated to variables so reloading a spilled value never causes cascading spills. |
| `x18` | **Strictly reserved** by the macOS Apple Silicon ABI (never emitted or modified). |
| `x19`–`x28` | Allocatable **callee-saved** pool (10 regs), preferred for variables live across `CALL` sites (saved/restored in pairs only when used). |
| `x29` (`fp`), `x30` (`lr`), `sp` | Frame pointer, link register, and strictly **16-byte-aligned** stack pointer. |

---

## 2. Linear Scan Register Allocator & Mach-O Stack Frame (`include/codegen/register_allocator.hpp/.cpp`)

All allocation structures are built on custom C++17 arrays and `NodeList<T>` (no STL map/vector wrappers):

- **`RegisterDescriptor`:** Fixed 31-slot GP register table tracking `allocatable`, `calleeSaved`, `dirty`, `usedInFunction`, and active `occupants`.
- **`AddressDescriptor`:** Custom `NodeList<AddressEntry>` table tracking whether each variable lives in a physical register, in stack memory (`[sp, #offset]`), in both, as a stack-resident aggregate (arrays & structs), or in Mach-O `__DATA,__data` (`static` locals).
- **Linear Scan Allocation & Spilling:** Uses Phase 6's `DataFlowAnalyzer::analyzeLiveness()` to build `[startPos, endPos]` intervals and detect `crossesCall`. When all allocatable registers are active, spills the interval with the **furthest `endPos`** to an 8-byte stack slot (`str xN, [sp, #off]`), reloaded on demand via `x16`/`x17` (`ldr x16, [sp, #off]`).
- **`StackFrameLayout`:** Reserves stack slots for local arrays/structs and spill slots, followed by used callee-saved register pairs (`x19`–`x28`), followed by saved `(x29, x30)`, rounding `totalFrameSize` up to a multiple of **16 bytes**.

---

## 3. AArch64 Instruction Selection & Hardware Addressing (`include/codegen/arm64_emitter.hpp/.cpp`)

- **Structured Instructions (`ARM64Insn`):** Every emitted directive, label, and instruction is stored with structured fields (`mnemonic`, `op1..op4`) so the peephole optimizer can pattern-match directly.
- **Arithmetic & Comparisons:**
  - Integer math: `add`, `sub`, `mul`, `sdiv`, `msub` (`%`), `neg`, `cmp` + `cset`.
  - Mixed `float`/`int` math: IEEE-754 double `scvtf`, `fadd`, `fsub`, `fmul`, `fdiv`, `fneg`, `fcmp`.
  - **Compare + Branch Fusion:** Fuses relational TAC followed by `IF_FALSE_GOTO`/`IF_TRUE_GOTO` directly into `cmp` + `b.ge` / `b.ne` / `b.lt` / `b.eq` + explicit CFG fallthrough branch.
- **Multidimensional Array & Struct Hardware Addressing:**
  - Fuses `tOff = idx * 4` + `[]=`/`=[]` into AArch64 scaled register-offset addressing (`str wN, [x16, xIdx, lsl #2]` / `ldrsw xDst, [x16, xIdx, lsl #2]`).
  - Struct fields use exact byte widths (`str w`/`ldrsw` 4B `int`, `fcvt` + `str s0`/`ldr s0` 4B `float`, `strb`/`ldrb` 1B `bool`/`char`).
- **macOS Darwin Variadic ABI (`_printf` & `_scanf`):**
  - Lowers `print(...)` and `input(...)` to Mach-O `_printf` and `_scanf` passing the format string in `x0` and **all variadic arguments on the 16-byte-aligned stack at `[sp, #0]`** (per Apple Silicon Darwin ABI), plus Mach-O `__TEXT,__cstring`, `__TEXT,__const`, and `__DATA,__data` sections and `io.citu` helpers (`_printLine`, `_printDivider`).

---

## 4. Hardware Peephole Optimizer (`ARM64Emitter::runPeepholePass`)

Iteratively scans adjacent `ARM64Insn` windows to apply hardware-level cleanups:
1. `str R, [base, off]` followed by `ldr R, [base, off]` → deletes the redundant `ldr`.
2. `str R1, [base, off]` followed by `ldr R2, [base, off]` → rewrites the `ldr` into faster `mov R2, R1` (or `fmov`).
3. `mov R, R` / `fmov D, D` and reverse back-to-back `mov A, B ; mov B, A` → deleted.
4. `b L_next` immediately preceding label `L_next:` → deletes the fallthrough branch.
5. `add R, R, #0` / `sub R, R, #0` → deleted.

---

## 5. CLI Usage & Native Execution on Apple Silicon

```bash
# Compile a Citu program through all stages (emits .prep through .s)
./citu examples/01_grade_calculator.citu --emit-all

# Emit only Apple Silicon AArch64 assembly
./citu examples/02_matrix_sensor_stats.citu --emit-asm

# Assemble, link, and execute natively on macOS Apple Silicon (M-series)
clang examples/03_inventory_struct.s -o inventory.out
./inventory.out
```

All three golden sample programs (`01_grade_calculator.s`, `02_matrix_sensor_stats.s`, `03_inventory_struct.s`) assemble cleanly with Apple `clang` and execute natively on Apple Silicon M4 with exact expected output.

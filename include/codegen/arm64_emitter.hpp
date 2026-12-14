#ifndef CITU_ARM64_EMITTER_HPP
#define CITU_ARM64_EMITTER_HPP

#include "../common/error_reporter.hpp"
#include "../common/node_list.hpp"
#include "../ir/cfg.hpp"
#include "../semantic/symbol_table.hpp"
#include "register_allocator.hpp"
#include <string>

namespace citu {

// ============================================================================
// ARM64Insn — Structured Single Line of Apple Silicon AArch64 Assembly
// Structured fields (mnemonic + op1..op4) allow Sub-Phase 7.3's peephole
// optimizer to match redundant STR/LDR and MOV patterns cleanly without regex.
// ============================================================================
enum class ARM64InsnKind {
    Directive,
    Label,
    Comment,
    Instruction,
    Blank
};

struct ARM64Insn {
    ARM64InsnKind kind;
    std::string   mnemonic;
    std::string   op1;
    std::string   op2;
    std::string   op3;
    std::string   op4;
    std::string   rawText;

    ARM64Insn()
        : kind(ARM64InsnKind::Blank),
          mnemonic(""), op1(""), op2(""), op3(""), op4(""), rawText("") {}

    static ARM64Insn makeDirective(const std::string& text) {
        ARM64Insn ins;
        ins.kind = ARM64InsnKind::Directive;
        ins.rawText = text;
        return ins;
    }

    static ARM64Insn makeLabel(const std::string& label) {
        ARM64Insn ins;
        ins.kind = ARM64InsnKind::Label;
        ins.rawText = label;
        return ins;
    }

    static ARM64Insn makeComment(const std::string& text) {
        ARM64Insn ins;
        ins.kind = ARM64InsnKind::Comment;
        ins.rawText = text;
        return ins;
    }

    static ARM64Insn makeBlank() {
        ARM64Insn ins;
        ins.kind = ARM64InsnKind::Blank;
        return ins;
    }

    static ARM64Insn makeOp(const std::string& mnem,
                            const std::string& a1 = "",
                            const std::string& a2 = "",
                            const std::string& a3 = "",
                            const std::string& a4 = "") {
        ARM64Insn ins;
        ins.kind = ARM64InsnKind::Instruction;
        ins.mnemonic = mnem;
        ins.op1 = a1;
        ins.op2 = a2;
        ins.op3 = a3;
        ins.op4 = a4;
        return ins;
    }

    std::string format() const;
};

// ============================================================================
// Constant Pool & Static Data Entries (Mach-O __TEXT,__cstring / __DATA,__data)
// ============================================================================
struct StringConstEntry {
    std::string label;   // e.g. ".LC_str_0"
    std::string literal; // raw quoted literal e.g. "\"Hello\\n\""

    StringConstEntry() : label(""), literal("") {}
    StringConstEntry(const std::string& l, const std::string& lit)
        : label(l), literal(lit) {}
};

struct FloatConstEntry {
    std::string label;   // e.g. ".LC_flt_0"
    double      value;

    FloatConstEntry() : label(""), value(0.0) {}
    FloatConstEntry(const std::string& l, double v) : label(l), value(v) {}
};

struct StaticDataEntry {
    std::string label;    // e.g. "_citu_static_acceptReading_validCount"
    int         byteSize; // 8 bytes
    std::string initVal;  // load-time constant initializer ("0" by default)

    StaticDataEntry() : label(""), byteSize(8), initVal("0") {}
    StaticDataEntry(const std::string& l, int sz, const std::string& init = "0")
        : label(l), byteSize(sz), initVal(init) {}
};

// ============================================================================
// PeepholeStats — Hardware Peephole Optimization Counters (Sub-Phase 7.3)
// ============================================================================
struct PeepholeStats {
    int redundantLoadsEliminated;
    int loadToMoveRewrites;
    int redundantMovesEliminated;
    int fallthroughBranchesEliminated;
    int noopArithEliminated;

    PeepholeStats()
        : redundantLoadsEliminated(0),
          loadToMoveRewrites(0),
          redundantMovesEliminated(0),
          fallthroughBranchesEliminated(0),
          noopArithEliminated(0) {}

    int totalChanges() const {
        return redundantLoadsEliminated + loadToMoveRewrites +
               redundantMovesEliminated + fallthroughBranchesEliminated +
               noopArithEliminated;
    }

    std::string summary() const;
};

// ============================================================================
// ARM64FunctionAsm — Structured Assembly for One Compiled Function
// ============================================================================
struct ARM64FunctionAsm {
    std::string          functionName;
    FunctionAllocation   allocation;
    NodeList<ARM64Insn>  instructions;

    ARM64FunctionAsm() : functionName(""), allocation(), instructions() {}
};

// ============================================================================
// ARM64Emitter — AArch64 (Apple Silicon / Mach-O) Code Generator & Optimizer
//   - Mach-O prologue/epilogue with 16-byte aligned SP, fp/lr & callee-saved pairs
//   - Integer math (ADD, SUB, MUL, SDIV, MSUB, NEG) & IEEE-754 double FP math
//   - Comparisons & fused conditional branches (CMP + B.EQ/B.NE/B.LT/B.GE, B)
//   - Hardware scaled addressing for multidimensional arrays ([xBase, xIdx, lsl #2])
//   - Byte-accurate struct field addressing (w/s/b according to field type)
//   - macOS AArch64 variadic ABI calls to _printf and _scanf (stack varargs)
//   - Hardware peephole optimizer (STR/LDR cleanup, self-moves, fallthrough B)
// ============================================================================
class ARM64Emitter {
private:
    RegisterAllocator          allocator_;
    NodeList<ARM64FunctionAsm> functions_;
    NodeList<StringConstEntry> stringPool_;
    NodeList<FloatConstEntry>  floatPool_;
    NodeList<StaticDataEntry>  staticData_;
    NodeList<std::string>      floatVarsInFunc_;
    PeepholeStats              peepholeStats_;
    bool                       needPrintLineHelper_;
    bool                       needPrintDividerHelper_;

    // Constant pool & static registration
    std::string internString(const std::string& quotedLiteral);
    std::string internFloat(double val);
    void registerStaticVar(const std::string& label, int byteSize,
                           const std::string& initVal = "0");

    // Type classification helpers for mixed int/float selection & struct field width
    void initFloatVarTracking(const CFG* cfg,
                              const FunctionAllocation& alloc,
                              const SymbolTable* symtab);
    bool isFloatVar(const std::string& name) const;
    void markFloatVar(const std::string& name);
    bool isFloatOperand(const std::string& opnd) const;
    std::string resolveAggregateFieldType(const std::string& baseName,
                                          int byteOffset,
                                          const FunctionAllocation& alloc,
                                          const SymbolTable* symtab) const;

    // Label & immediate helpers
    static std::string blockAsmLabel(const std::string& funcName,
                                     const std::string& blkLabel);
    static std::string invertCondition(const std::string& relOp);
    static std::string mapCondition(const std::string& relOp);
    static bool parseCharLiteral(const std::string& s, long long& outCode);

    void emitLoadImmediate(NodeList<ARM64Insn>& out,
                           ARM64Reg dst,
                           long long imm) const;
    void emitLoadOperand(NodeList<ARM64Insn>& out,
                         const std::string& opnd,
                         ARM64Reg targetReg,
                         const FunctionAllocation& alloc);
    ARM64Reg ensureOperandInReg(NodeList<ARM64Insn>& out,
                                const std::string& opnd,
                                ARM64Reg scratchFallback,
                                const FunctionAllocation& alloc);
    ARM64Reg destinationRegFor(const std::string& varName,
                               ARM64Reg scratchFallback,
                               const FunctionAllocation& alloc) const;
    void emitStoreResult(NodeList<ARM64Insn>& out,
                         const std::string& varName,
                         ARM64Reg srcReg,
                         const FunctionAllocation& alloc);

    void emitPrologue(NodeList<ARM64Insn>& out,
                      const CFG* cfg,
                      const FunctionAllocation& alloc,
                      const SymbolTable* symtab);
    void emitEpilogue(NodeList<ARM64Insn>& out,
                      const FunctionAllocation& alloc);

    // Instruction selection for a single BasicBlock (including scaled index fusion
    // and compare+branch fusion)
    void emitBasicBlock(NodeList<ARM64Insn>& out,
                        const CFG* cfg,
                        const BasicBlock* blk,
                        const FunctionAllocation& alloc,
                        const SymbolTable* symtab);

    // Emit indexed memory store ('[]=') and load ('=[]'), using ARM64 LSL #2/#3 when applicable
    void emitIndexedStore(NodeList<ARM64Insn>& out,
                          const std::string& baseName,
                          const std::string& offsetOpnd,
                          const std::string& valueOpnd,
                          const std::string& scaledIdxVar,
                          int scaleShift,
                          const FunctionAllocation& alloc,
                          const SymbolTable* symtab);
    void emitIndexedLoad(NodeList<ARM64Insn>& out,
                         const std::string& dstVar,
                         const std::string& baseName,
                         const std::string& offsetOpnd,
                         const std::string& scaledIdxVar,
                         int scaleShift,
                         const FunctionAllocation& alloc,
                         const SymbolTable* symtab);

    // Sub-Phase 7.3: macOS Apple Silicon variadic ABI lowering for print/input & io helpers
    bool tryEmitBuiltinRuntimeCall(NodeList<ARM64Insn>& out,
                                   const std::string& callee,
                                   const NodeList<std::string>& args,
                                   const std::string& resultVar,
                                   const FunctionAllocation& alloc);
    void emitIOHelperFunctions(const IRProgram& program);

public:
    explicit ARM64Emitter(int maxAllocatableRegs = 17)
        : allocator_(maxAllocatableRegs),
          functions_(),
          stringPool_(),
          floatPool_(),
          staticData_(),
          floatVarsInFunc_(),
          peepholeStats_(),
          needPrintLineHelper_(false),
          needPrintDividerHelper_(false) {}

    // Lower an entire optimized IRProgram into Apple Silicon AArch64 assembly
    // (automatically runs the hardware peephole optimizer unless disabled)
    void emitProgram(const IRProgram& program,
                     const SymbolTable* symtab = nullptr,
                     bool runPeephole = true);

    // Sub-Phase 7.3: Hardware Peephole Optimizer (standalone callable for unit tests)
    static bool runPeepholePass(NodeList<ARM64Insn>& insns, PeepholeStats& stats);
    void runPeepholeOptimizer();

    const PeepholeStats& peepholeStats() const { return peepholeStats_; }
    const NodeList<ARM64FunctionAsm>& functions() const { return functions_; }
    NodeList<ARM64FunctionAsm>& functions() { return functions_; }
    const NodeList<StringConstEntry>& stringPool() const { return stringPool_; }
    const NodeList<FloatConstEntry>& floatPool() const { return floatPool_; }
    const NodeList<StaticDataEntry>& staticData() const { return staticData_; }

    const ARM64FunctionAsm* findFunction(const std::string& name) const;

    // Format complete Apple Silicon Mach-O assembly (.s)
    std::string formatAssembly(const std::string& sourceFileName = "") const;

    // Write assembly to <outputPath> (.s)
    bool writeAssemblyFile(const std::string& sourceFileName,
                           const std::string& outputPath,
                           ErrorList& errors) const;
};

} // namespace citu

#endif // CITU_ARM64_EMITTER_HPP

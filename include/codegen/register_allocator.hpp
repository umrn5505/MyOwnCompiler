#ifndef CITU_REGISTER_ALLOCATOR_HPP
#define CITU_REGISTER_ALLOCATOR_HPP

#include "../common/node_list.hpp"
#include "../ir/cfg.hpp"
#include "../semantic/symbol_table.hpp"
#include <cstddef>
#include <string>

namespace citu {

// ============================================================================
// ARM64Reg — Apple Silicon (AArch64 / Mach-O) Physical General-Purpose Registers
// Convention:
//   X0..X7   : ABI arguments & return value (X0)
//   X8       : Indirect result location register
//   X9..X15  : Allocatable caller-saved temporaries (7 regs)
//   X16, X17 : Dedicated scratch / spill-reload registers (IP0, IP1)
//   X18      : RESERVED by macOS Apple Silicon ABI (NEVER touched)
//   X19..X28 : Allocatable callee-saved registers (10 regs, saved in pairs)
//   X29 (FP) : Frame pointer
//   X30 (LR) : Link register
//   SP / XZR : Stack pointer / Zero register
// ============================================================================
enum class ARM64Reg : int {
    X0 = 0,  X1,  X2,  X3,  X4,  X5,  X6,  X7,
    X8,      X9,  X10, X11, X12, X13, X14, X15,
    X16,     X17, X18, X19, X20, X21, X22, X23,
    X24,     X25, X26, X27, X28, X29, X30,
    SP = 31,
    XZR = 32,
    NONE = -1
};

static constexpr int kARM64NumGPRegs = 31; // X0..X30

std::string arm64RegName64(ARM64Reg reg);
std::string arm64RegName32(ARM64Reg reg);
bool isARM64CalleeSaved(ARM64Reg reg);
bool isARM64AllocatableByABI(ARM64Reg reg);

// ============================================================================
// RegisterDescriptor — Tracks Which IR Variables/Temporaries Live in Each Reg
// ============================================================================
struct RegSlot {
    ARM64Reg              reg;
    bool                  allocatable;
    bool                  calleeSaved;
    bool                  dirty;
    bool                  usedInFunction;
    NodeList<std::string> occupants; // IR variables/temps currently held here

    RegSlot()
        : reg(ARM64Reg::NONE),
          allocatable(false),
          calleeSaved(false),
          dirty(false),
          usedInFunction(false),
          occupants() {}
};

class RegisterDescriptor {
private:
    RegSlot slots_[kARM64NumGPRegs];

public:
    explicit RegisterDescriptor(int maxAllocatableRegs = 17);

    void reset(int maxAllocatableRegs = 17);

    // Bind an IR variable/temporary to a physical register
    void bind(ARM64Reg reg, const std::string& varName, bool markDirty = false);

    // Remove a variable from a physical register
    void unbind(ARM64Reg reg, const std::string& varName);

    // Clear all occupants of a register
    void clearReg(ARM64Reg reg);

    bool isAllocatable(ARM64Reg reg) const;
    bool isFree(ARM64Reg reg) const;
    bool isDirty(ARM64Reg reg) const;
    void setDirty(ARM64Reg reg, bool dirty);
    bool contains(ARM64Reg reg, const std::string& varName) const;

    const NodeList<std::string>& occupantsOf(ARM64Reg reg) const;

    // Find a free allocatable register (preferring X19..X28 when crossesCall is true,
    // otherwise preferring caller-saved X9..X15). Returns ARM64Reg::NONE if all busy.
    ARM64Reg findFreeReg(bool preferCalleeSaved) const;

    // Total number of allocatable registers configured in this pool
    int allocatableCount() const;

    // Returns all callee-saved registers (X19..X28) that were used at least once
    NodeList<ARM64Reg> usedCalleeSavedRegs() const;
};

// ============================================================================
// AddressDescriptor — Tracks Whether Each Variable Lives in a Reg, RAM, or Both
// ============================================================================
struct AddressEntry {
    std::string varName;
    std::string dataType;     // "int", "float", "bool", "char", "string", struct name
    ARM64Reg    reg;          // Physical register if inReg == true, else NONE
    bool        inReg;
    bool        inMemory;
    int         stackOffset;  // Byte offset from SP (>= 0 if inMemory && !isStatic)
    int         byteSize;     // 8 for scalar/spill slot; full byte size for arrays/structs
    bool        isAggregate;  // Arrays & structs always live in RAM (stack slot)
    bool        isStatic;     // Static locals live in Mach-O __DATA,__data
    std::string staticLabel;  // e.g. "_citu_static_acceptReading_validCount"

    AddressEntry()
        : varName(""),
          dataType("int"),
          reg(ARM64Reg::NONE),
          inReg(false),
          inMemory(false),
          stackOffset(-1),
          byteSize(8),
          isAggregate(false),
          isStatic(false),
          staticLabel("") {}
};

class AddressDescriptor {
private:
    NodeList<AddressEntry> entries_;

public:
    AddressDescriptor() : entries_() {}

    void clear() { entries_.clear(); }
    size_t size() const { return entries_.size(); }

    AddressEntry& getOrCreate(const std::string& varName);
    AddressEntry* find(const std::string& varName);
    const AddressEntry* find(const std::string& varName) const;

    void setRegister(const std::string& varName, ARM64Reg reg);
    void clearRegister(const std::string& varName);
    void setStackHome(const std::string& varName, int offset, int byteSize);
    void setStaticHome(const std::string& varName, const std::string& label);

    const NodeList<AddressEntry>& entries() const { return entries_; }
};

// ============================================================================
// LiveInterval & SpillInstruction — Linear Scan Intervals & Spill/Reload Records
// ============================================================================
struct LiveInterval {
    std::string varName;
    int         startPos;      // First linearized instruction index
    int         endPos;        // Last linearized instruction index (extended via liveness)
    bool        crossesCall;   // True if any CALL executes strictly inside (startPos, endPos)
    ARM64Reg    assignedReg;   // Physical register if allocated, else NONE
    bool        spilled;       // True if spilled to stack memory
    int         spillOffset;   // Stack offset (>= 0) when spilled

    LiveInterval()
        : varName(""),
          startPos(-1),
          endPos(-1),
          crossesCall(false),
          assignedReg(ARM64Reg::NONE),
          spilled(false),
          spillOffset(-1) {}
};

enum class SpillKind {
    Store, // STR <reg>, [sp, #<offset>]
    Load   // LDR <reg>, [sp, #<offset>]
};

struct SpillInstruction {
    SpillKind   kind;
    ARM64Reg    reg;
    int         stackOffset;
    std::string varName;

    SpillInstruction()
        : kind(SpillKind::Store), reg(ARM64Reg::NONE), stackOffset(0), varName("") {}
    SpillInstruction(SpillKind k, ARM64Reg r, int off, const std::string& name)
        : kind(k), reg(r), stackOffset(off), varName(name) {}

    // Formats as valid Apple Silicon AArch64 assembly:
    //   "str x9, [sp, #16]"  or  "ldr x16, [sp, #16]"
    std::string toARM64String() const;
};

// ============================================================================
// StackFrameLayout — 16-Byte Aligned Mach-O AArch64 Stack Frame Descriptor
// Memory layout from low SP to high (caller SP):
//   [0 .. localsBytes)                   : local aggregates, homed params & spill slots
//   [calleeSaveOffset .. fpLrOffset)     : saved callee-saved registers (X19..X28 pairs)
//   [fpLrOffset .. totalFrameSize)       : saved X29 (FP), X30 (LR) (16 bytes)
// ============================================================================
struct StackFrameLayout {
    int                localsAndSpillsBytes; // Unaligned sum of local/aggregate/spill slots
    int                calleeSavedBytes;     // 8 * count, rounded up to 16 bytes
    int                fpLrSaveOffset;       // Byte offset from SP where (x29, x30) are saved
    int                calleeSaveOffset;     // Byte offset from SP where callee-saved regs begin
    int                totalFrameSize;       // Strictly aligned to a multiple of 16 bytes
    NodeList<ARM64Reg> savedCalleeRegs;      // Exact callee-saved regs to stp/ldp

    StackFrameLayout()
        : localsAndSpillsBytes(0),
          calleeSavedBytes(0),
          fpLrSaveOffset(0),
          calleeSaveOffset(0),
          totalFrameSize(16),
          savedCalleeRegs() {}

    static int alignUp(int value, int alignment);
};

// ============================================================================
// FunctionAllocation — Complete Register + Stack Plan for One Function CFG
// ============================================================================
struct FunctionAllocation {
    std::string                functionName;
    RegisterDescriptor         regDesc;
    AddressDescriptor          addrDesc;
    NodeList<LiveInterval>     intervals;
    NodeList<SpillInstruction> spillPlan;
    StackFrameLayout           frame;
    int                        spilledCount;

    FunctionAllocation()
        : functionName(""),
          regDesc(),
          addrDesc(),
          intervals(),
          spillPlan(),
          frame(),
          spilledCount(0) {}

    const LiveInterval* findInterval(const std::string& varName) const;
    std::string formatSummary() const;
};

// ============================================================================
// RegisterAllocator — Linear Scan AArch64 Register Allocator (Sub-Phase 7.1)
// Consumes Phase 6's CFG + DataFlowAnalyzer liveness + Phase 4's SymbolTable
// to produce a complete FunctionAllocation with 16-byte Mach-O stack alignment.
// ============================================================================
class RegisterAllocator {
private:
    int maxAllocatableRegs_; // Default 17 (X9..X15 + X19..X28); configurable for spill tests

    static int alignUp8(int val);
    static void collectFunctionSymbols(const ScopeTable* scope,
                                       NodeList<const SymbolEntry*>& outSyms);
    static const ScopeTable* findFunctionScope(const SymbolTable* symtab,
                                               const std::string& funcName);

    void computeLiveIntervals(const CFG* cfg,
                              const AddressDescriptor& addrDesc,
                              NodeList<LiveInterval>& outIntervals) const;

public:
    explicit RegisterAllocator(int maxAllocatableRegs = 17)
        : maxAllocatableRegs_(maxAllocatableRegs) {}

    // Run Linear Scan register allocation and build the Mach-O stack frame layout
    FunctionAllocation allocateFunction(const CFG* cfg,
                                        const SymbolTable* symtab = nullptr) const;

    // Helpers for Sub-Phase 7.2 ARM64Emitter to emit spill STR / reload LDR
    static SpillInstruction makeSpillStore(ARM64Reg srcReg, int stackOffset, const std::string& varName);
    static SpillInstruction makeSpillLoad(ARM64Reg dstReg, int stackOffset, const std::string& varName);

    // Dedicated scratch registers guaranteed never allocated by Linear Scan
    static constexpr ARM64Reg SCRATCH_REG_1 = ARM64Reg::X16;
    static constexpr ARM64Reg SCRATCH_REG_2 = ARM64Reg::X17;
};

} // namespace citu

#endif // CITU_REGISTER_ALLOCATOR_HPP

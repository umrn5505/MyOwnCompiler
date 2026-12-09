#include "../../include/codegen/register_allocator.hpp"
#include "../../include/optimizer/data_flow.hpp"
#include "../../include/optimizer/local_optimizer.hpp"

#include <sstream>

namespace citu {

// ============================================================================
// ARM64 Register Helpers
// ============================================================================
std::string arm64RegName64(ARM64Reg reg) {
    int idx = static_cast<int>(reg);
    if (idx >= 0 && idx <= 30) {
        return "x" + std::to_string(idx);
    }
    if (reg == ARM64Reg::SP) return "sp";
    if (reg == ARM64Reg::XZR) return "xzr";
    return "<none>";
}

std::string arm64RegName32(ARM64Reg reg) {
    int idx = static_cast<int>(reg);
    if (idx >= 0 && idx <= 30) {
        return "w" + std::to_string(idx);
    }
    if (reg == ARM64Reg::XZR) return "wzr";
    return "<none>";
}

bool isARM64CalleeSaved(ARM64Reg reg) {
    int idx = static_cast<int>(reg);
    return idx >= 19 && idx <= 28;
}

bool isARM64AllocatableByABI(ARM64Reg reg) {
    int idx = static_cast<int>(reg);
    // Caller-saved temps: X9..X15 (7 regs); Callee-saved: X19..X28 (10 regs)
    // X0..X8 reserved for ABI calls/returns; X16/X17 scratch; X18 macOS reserved; X29/X30 FP/LR
    return (idx >= 9 && idx <= 15) || (idx >= 19 && idx <= 28);
}

// ============================================================================
// RegisterDescriptor
// ============================================================================
RegisterDescriptor::RegisterDescriptor(int maxAllocatableRegs) {
    reset(maxAllocatableRegs);
}

void RegisterDescriptor::reset(int maxAllocatableRegs) {
    for (int i = 0; i < kARM64NumGPRegs; ++i) {
        ARM64Reg r = static_cast<ARM64Reg>(i);
        slots_[i].reg = r;
        slots_[i].allocatable = false;
        slots_[i].calleeSaved = isARM64CalleeSaved(r);
        slots_[i].dirty = false;
        slots_[i].usedInFunction = false;
        slots_[i].occupants.clear();
    }

    // Enable allocatable pool in clean priority order:
    // Caller-saved X9..X15 first, then callee-saved X19..X28 (up to maxAllocatableRegs).
    // When maxAllocatableRegs is restricted (e.g., 2 or 3 in spill tests), enable
    // at least one callee-saved register if >= 2 so cross-call preference can still be tested.
    static const int kPoolOrder[17] = {
        9, 10, 11, 12, 13, 14, 15,
        19, 20, 21, 22, 23, 24, 25, 26, 27, 28
    };
    int limit = maxAllocatableRegs;
    if (limit < 1) limit = 1;
    if (limit > 17) limit = 17;
    for (int i = 0; i < limit; ++i) {
        slots_[kPoolOrder[i]].allocatable = true;
    }
}

void RegisterDescriptor::bind(ARM64Reg reg, const std::string& varName, bool markDirty) {
    int idx = static_cast<int>(reg);
    if (idx < 0 || idx >= kARM64NumGPRegs || varName.empty()) return;
    RegSlot& slot = slots_[idx];
    slot.usedInFunction = true;
    if (markDirty) slot.dirty = true;
    for (size_t i = 0; i < slot.occupants.size(); ++i) {
        if (slot.occupants[i] == varName) return;
    }
    slot.occupants.push_back(varName);
}

void RegisterDescriptor::unbind(ARM64Reg reg, const std::string& varName) {
    int idx = static_cast<int>(reg);
    if (idx < 0 || idx >= kARM64NumGPRegs) return;
    RegSlot& slot = slots_[idx];
    NodeList<std::string> kept;
    for (size_t i = 0; i < slot.occupants.size(); ++i) {
        if (slot.occupants[i] != varName) {
            kept.push_back(slot.occupants[i]);
        }
    }
    slot.occupants.clear();
    for (size_t i = 0; i < kept.size(); ++i) {
        slot.occupants.push_back(kept[i]);
    }
    if (slot.occupants.empty()) {
        slot.dirty = false;
    }
}

void RegisterDescriptor::clearReg(ARM64Reg reg) {
    int idx = static_cast<int>(reg);
    if (idx < 0 || idx >= kARM64NumGPRegs) return;
    slots_[idx].occupants.clear();
    slots_[idx].dirty = false;
}

bool RegisterDescriptor::isAllocatable(ARM64Reg reg) const {
    int idx = static_cast<int>(reg);
    if (idx < 0 || idx >= kARM64NumGPRegs) return false;
    return slots_[idx].allocatable;
}

bool RegisterDescriptor::isFree(ARM64Reg reg) const {
    int idx = static_cast<int>(reg);
    if (idx < 0 || idx >= kARM64NumGPRegs) return false;
    return slots_[idx].allocatable && slots_[idx].occupants.empty();
}

bool RegisterDescriptor::isDirty(ARM64Reg reg) const {
    int idx = static_cast<int>(reg);
    if (idx < 0 || idx >= kARM64NumGPRegs) return false;
    return slots_[idx].dirty;
}

void RegisterDescriptor::setDirty(ARM64Reg reg, bool dirty) {
    int idx = static_cast<int>(reg);
    if (idx < 0 || idx >= kARM64NumGPRegs) return;
    slots_[idx].dirty = dirty;
}

bool RegisterDescriptor::contains(ARM64Reg reg, const std::string& varName) const {
    int idx = static_cast<int>(reg);
    if (idx < 0 || idx >= kARM64NumGPRegs) return false;
    const NodeList<std::string>& occ = slots_[idx].occupants;
    for (size_t i = 0; i < occ.size(); ++i) {
        if (occ[i] == varName) return true;
    }
    return false;
}

const NodeList<std::string>& RegisterDescriptor::occupantsOf(ARM64Reg reg) const {
    static const NodeList<std::string> kEmpty;
    int idx = static_cast<int>(reg);
    if (idx < 0 || idx >= kARM64NumGPRegs) return kEmpty;
    return slots_[idx].occupants;
}

ARM64Reg RegisterDescriptor::findFreeReg(bool preferCalleeSaved) const {
    if (preferCalleeSaved) {
        // First try X19..X28 so values survive across BL calls without caller-save spills
        for (int i = 19; i <= 28; ++i) {
            if (slots_[i].allocatable && slots_[i].occupants.empty()) {
                return static_cast<ARM64Reg>(i);
            }
        }
        // Fallback to X9..X15 if all callee-saved regs are busy
        for (int i = 9; i <= 15; ++i) {
            if (slots_[i].allocatable && slots_[i].occupants.empty()) {
                return static_cast<ARM64Reg>(i);
            }
        }
    } else {
        // First try cheap caller-saved X9..X15 (no prologue/epilogue save cost!)
        for (int i = 9; i <= 15; ++i) {
            if (slots_[i].allocatable && slots_[i].occupants.empty()) {
                return static_cast<ARM64Reg>(i);
            }
        }
        // Fallback to callee-saved X19..X28
        for (int i = 19; i <= 28; ++i) {
            if (slots_[i].allocatable && slots_[i].occupants.empty()) {
                return static_cast<ARM64Reg>(i);
            }
        }
    }
    return ARM64Reg::NONE;
}

int RegisterDescriptor::allocatableCount() const {
    int count = 0;
    for (int i = 0; i < kARM64NumGPRegs; ++i) {
        if (slots_[i].allocatable) ++count;
    }
    return count;
}

NodeList<ARM64Reg> RegisterDescriptor::usedCalleeSavedRegs() const {
    NodeList<ARM64Reg> used;
    for (int i = 19; i <= 28; ++i) {
        if (slots_[i].usedInFunction) {
            used.push_back(static_cast<ARM64Reg>(i));
        }
    }
    return used;
}

// ============================================================================
// AddressDescriptor
// ============================================================================
AddressEntry& AddressDescriptor::getOrCreate(const std::string& varName) {
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].varName == varName) {
            return entries_[i];
        }
    }
    AddressEntry e;
    e.varName = varName;
    entries_.push_back(e);
    return entries_[entries_.size() - 1];
}

AddressEntry* AddressDescriptor::find(const std::string& varName) {
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].varName == varName) {
            return &entries_[i];
        }
    }
    return nullptr;
}

const AddressEntry* AddressDescriptor::find(const std::string& varName) const {
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].varName == varName) {
            return &entries_[i];
        }
    }
    return nullptr;
}

void AddressDescriptor::setRegister(const std::string& varName, ARM64Reg reg) {
    AddressEntry& e = getOrCreate(varName);
    e.reg = reg;
    e.inReg = (reg != ARM64Reg::NONE);
}

void AddressDescriptor::clearRegister(const std::string& varName) {
    AddressEntry* e = find(varName);
    if (e != nullptr) {
        e->reg = ARM64Reg::NONE;
        e->inReg = false;
    }
}

void AddressDescriptor::setStackHome(const std::string& varName, int offset, int byteSize) {
    AddressEntry& e = getOrCreate(varName);
    e.stackOffset = offset;
    e.byteSize = byteSize;
    e.inMemory = true;
}

void AddressDescriptor::setStaticHome(const std::string& varName, const std::string& label) {
    AddressEntry& e = getOrCreate(varName);
    e.isStatic = true;
    e.inMemory = true;
    e.staticLabel = label;
}

// ============================================================================
// SpillInstruction & StackFrameLayout
// ============================================================================
std::string SpillInstruction::toARM64String() const {
    std::ostringstream out;
    out << (kind == SpillKind::Store ? "str " : "ldr ")
        << arm64RegName64(reg) << ", [sp, #" << stackOffset << "]";
    return out.str();
}

int StackFrameLayout::alignUp(int value, int alignment) {
    if (alignment <= 0) return value;
    int rem = value % alignment;
    return (rem == 0) ? value : (value + alignment - rem);
}

// ============================================================================
// FunctionAllocation
// ============================================================================
const LiveInterval* FunctionAllocation::findInterval(const std::string& varName) const {
    for (size_t i = 0; i < intervals.size(); ++i) {
        if (intervals[i].varName == varName) {
            return &intervals[i];
        }
    }
    return nullptr;
}

std::string FunctionAllocation::formatSummary() const {
    std::ostringstream out;
    out << "FUNCTION " << functionName
        << " | frame=" << frame.totalFrameSize << "B (16B-aligned)"
        << " | calleeSaved=" << frame.savedCalleeRegs.size()
        << " | intervals=" << intervals.size()
        << " | spilled=" << spilledCount << "\n";
    for (size_t i = 0; i < intervals.size(); ++i) {
        const LiveInterval& iv = intervals[i];
        out << "  " << iv.varName << " [" << iv.startPos << ", " << iv.endPos << "]"
            << (iv.crossesCall ? " (crosses-call)" : "") << " -> ";
        if (iv.spilled) {
            out << "SPILL [sp, #" << iv.spillOffset << "]\n";
        } else {
            out << arm64RegName64(iv.assignedReg) << "\n";
        }
    }
    return out.str();
}

// ============================================================================
// RegisterAllocator — Linear Scan + Mach-O Stack Frame Layout
// ============================================================================
int RegisterAllocator::alignUp8(int val) {
    return StackFrameLayout::alignUp(val, 8);
}

const ScopeTable* RegisterAllocator::findFunctionScope(const SymbolTable* symtab,
                                                       const std::string& funcName) {
    if (symtab == nullptr) return nullptr;
    const NodeList<ScopeTable*>& scopes = symtab->allScopes();
    for (size_t i = 0; i < scopes.size(); ++i) {
        if (scopes[i]->isFunctionScope() && scopes[i]->label() == funcName) {
            return scopes[i];
        }
    }
    return nullptr;
}

void RegisterAllocator::collectFunctionSymbols(const ScopeTable* scope,
                                               NodeList<const SymbolEntry*>& outSyms) {
    if (scope == nullptr) return;
    const NodeList<std::string>& order = scope->insertionOrder();
    for (size_t i = 0; i < order.size(); ++i) {
        const SymbolEntry* sym = scope->lookupLocal(order[i]);
        if (sym != nullptr) {
            outSyms.push_back(sym);
        }
    }
    const NodeList<ScopeTable*>& children = scope->childScopes();
    for (size_t c = 0; c < children.size(); ++c) {
        collectFunctionSymbols(children[c], outSyms);
    }
}

void RegisterAllocator::computeLiveIntervals(const CFG* cfg,
                                             const AddressDescriptor& addrDesc,
                                             NodeList<LiveInterval>& outIntervals) const {
    outIntervals.clear();
    if (cfg == nullptr) return;

    LivenessInfo liveness = DataFlowAnalyzer::analyzeLiveness(cfg);
    const NodeList<BasicBlock*>& blocks = cfg->blocks();

    // Helper to locate or create a LiveInterval for scalar/temp variables
    // (skip aggregates like arrays/structs which always live in stack memory)
    auto touchVar = [&](const std::string& name, int pos) {
        if (name.empty() || LocalOptimizer::isAnyLiteral(name)) return;
        const AddressEntry* ae = addrDesc.find(name);
        if (ae != nullptr && (ae->isAggregate || ae->isStatic)) {
            return;
        }
        for (size_t i = 0; i < outIntervals.size(); ++i) {
            if (outIntervals[i].varName == name) {
                if (pos < outIntervals[i].startPos) outIntervals[i].startPos = pos;
                if (pos > outIntervals[i].endPos)   outIntervals[i].endPos = pos;
                return;
            }
        }
        LiveInterval iv;
        iv.varName = name;
        iv.startPos = pos;
        iv.endPos = pos;
        outIntervals.push_back(iv);
    };

    // Parameters are live starting at position 0
    const NodeList<std::string>& params = cfg->paramNames();
    for (size_t p = 0; p < params.size(); ++p) {
        touchVar(params[p], 0);
    }

    // Linearize all instructions across CFG blocks, recording per-block [start, end]
    // and positions of CALL instructions
    NodeList<int> blockStart;
    NodeList<int> blockEnd;
    NodeList<int> callPositions;
    int pos = 0;

    NodeList<std::string> uses;
    std::string def;

    for (size_t b = 0; b < blocks.size(); ++b) {
        const NodeList<Quadruple>& insns = blocks[b]->instructions();
        int bStart = pos;
        for (size_t i = 0; i < insns.size(); ++i) {
            const Quadruple& q = insns[i];
            if (q.op == "CALL") {
                callPositions.push_back(pos);
            }
            DataFlowAnalyzer::getInstructionUseDef(q, uses, def);
            for (size_t u = 0; u < uses.size(); ++u) {
                touchVar(uses[u], pos);
            }
            if (!def.empty()) {
                touchVar(def, pos);
            }
            ++pos;
        }
        int bEnd = (insns.empty()) ? bStart : (pos - 1);
        blockStart.push_back(bStart);
        blockEnd.push_back(bEnd);
    }

    // Extend intervals conservatively across block boundaries & loop back-edges
    // using Phase 6's exact LivenessInfo (IN[B] and OUT[B])!
    for (size_t b = 0; b < blocks.size(); ++b) {
        const BasicBlock* blk = blocks[b];
        NodeList<std::string> liveIn = liveness.liveInNames(blk);
        for (size_t i = 0; i < liveIn.size(); ++i) {
            touchVar(liveIn[i], blockStart[b]);
        }
        NodeList<std::string> liveOut = liveness.liveOutNames(blk);
        for (size_t i = 0; i < liveOut.size(); ++i) {
            touchVar(liveOut[i], blockEnd[b]);
        }
    }

    // Mark intervals that span across any CALL instruction (strictly inside [start, end))
    for (size_t i = 0; i < outIntervals.size(); ++i) {
        LiveInterval& iv = outIntervals[i];
        for (size_t c = 0; c < callPositions.size(); ++c) {
            int cPos = callPositions[c];
            if (iv.startPos < cPos && cPos < iv.endPos) {
                iv.crossesCall = true;
                break;
            }
        }
    }

    // Sort intervals by ascending startPos (tie-break by endPos) via insertion sort
    for (size_t i = 1; i < outIntervals.size(); ++i) {
        LiveInterval key = outIntervals[i];
        size_t j = i;
        while (j > 0 &&
               (outIntervals[j - 1].startPos > key.startPos ||
                (outIntervals[j - 1].startPos == key.startPos &&
                 outIntervals[j - 1].endPos > key.endPos))) {
            outIntervals[j] = outIntervals[j - 1];
            --j;
        }
        outIntervals[j] = key;
    }
}

FunctionAllocation RegisterAllocator::allocateFunction(const CFG* cfg,
                                                       const SymbolTable* symtab) const {
    FunctionAllocation alloc;
    if (cfg == nullptr) return alloc;

    alloc.functionName = cfg->functionName();
    alloc.regDesc.reset(maxAllocatableRegs_);

    int nextLocalOffset = 0;
    auto allocStackSlot = [&](int byteSize) -> int {
        int alignedSize = alignUp8(byteSize < 8 ? 8 : byteSize);
        int off = nextLocalOffset;
        nextLocalOffset += alignedSize;
        return off;
    };

    // 1. Pre-register static locals (Mach-O __DATA,__data) and aggregates (arrays/structs)
    const NodeList<std::string>& persistent = cfg->persistentVars();
    for (size_t i = 0; i < persistent.size(); ++i) {
        std::string label = "_citu_static_" + cfg->functionName() + "_" + persistent[i];
        alloc.addrDesc.setStaticHome(persistent[i], label);
    }

    const ScopeTable* fnScope = findFunctionScope(symtab, cfg->functionName());
    if (fnScope != nullptr && symtab != nullptr) {
        NodeList<const SymbolEntry*> syms;
        collectFunctionSymbols(fnScope, syms);

        for (size_t i = 0; i < syms.size(); ++i) {
            const SymbolEntry* sym = syms[i];
            if (sym->isStatic) {
                std::string label = "_citu_static_" + cfg->functionName() + "_" + sym->name;
                alloc.addrDesc.setStaticHome(sym->name, label);
                AddressEntry& ae = alloc.addrDesc.getOrCreate(sym->name);
                ae.dataType = sym->dataType;
                ae.byteSize = (sym->byteSize > 0) ? sym->byteSize : 8;
                continue;
            }

            // Detect arrays or struct variables -> reserve dedicated stack memory slot
            bool isStructVar = false;
            if (symtab->globalScope() != nullptr) {
                const SymbolEntry* typeSym = symtab->globalScope()->lookupLocal(sym->dataType);
                if (typeSym != nullptr && typeSym->category == SymbolCategory::StructType) {
                    isStructVar = true;
                }
            }

            if (sym->category == SymbolCategory::Array || isStructVar) {
                int sz = (sym->byteSize > 0) ? sym->byteSize : 8;
                int off = allocStackSlot(sz);
                AddressEntry& ae = alloc.addrDesc.getOrCreate(sym->name);
                ae.dataType = sym->dataType;
                ae.isAggregate = true;
                alloc.addrDesc.setStackHome(sym->name, off, alignUp8(sz));
            } else {
                // Record scalar dataType metadata for Sub-Phase 7.2 instruction selection
                AddressEntry& ae = alloc.addrDesc.getOrCreate(sym->name);
                ae.dataType = sym->dataType;
            }
        }
    }

    // Also scan TAC for any array/struct base names in '[]=' / '=[]' if symtab wasn't passed
    const NodeList<BasicBlock*>& blocks = cfg->blocks();
    for (size_t b = 0; b < blocks.size(); ++b) {
        const NodeList<Quadruple>& insns = blocks[b]->instructions();
        for (size_t i = 0; i < insns.size(); ++i) {
            const Quadruple& q = insns[i];
            std::string base;
            if (q.op == "[]=") base = q.result;
            else if (q.op == "=[]") base = q.arg1;
            if (!base.empty()) {
                AddressEntry* ae = alloc.addrDesc.find(base);
                if (ae == nullptr || !ae->isAggregate) {
                    int off = allocStackSlot(64);
                    AddressEntry& entry = alloc.addrDesc.getOrCreate(base);
                    entry.isAggregate = true;
                    alloc.addrDesc.setStackHome(base, off, 64);
                }
            }
        }
    }

    // 2. Compute live intervals for all scalar variables and temporaries
    computeLiveIntervals(cfg, alloc.addrDesc, alloc.intervals);

    // 3. Poletto & Sarkar Linear Scan Register Allocation with Furthest-End-Point Spilling
    NodeList<size_t> activeIndices; // indices into alloc.intervals, kept sorted by ascending endPos

    auto insertActiveSorted = [&](size_t ivIdx) {
        activeIndices.push_back(ivIdx);
        size_t j = activeIndices.size() - 1;
        while (j > 0 &&
               alloc.intervals[activeIndices[j - 1]].endPos >
               alloc.intervals[activeIndices[j]].endPos) {
            size_t tmp = activeIndices[j - 1];
            activeIndices[j - 1] = activeIndices[j];
            activeIndices[j] = tmp;
            --j;
        }
    };

    auto removeActiveAt = [&](size_t posInActive) {
        NodeList<size_t> kept;
        for (size_t k = 0; k < activeIndices.size(); ++k) {
            if (k != posInActive) kept.push_back(activeIndices[k]);
        }
        activeIndices.clear();
        for (size_t k = 0; k < kept.size(); ++k) {
            activeIndices.push_back(kept[k]);
        }
    };

    for (size_t i = 0; i < alloc.intervals.size(); ++i) {
        LiveInterval& cur = alloc.intervals[i];

        // 3a. Expire intervals that ended before cur.startPos
        size_t k = 0;
        while (k < activeIndices.size()) {
            LiveInterval& act = alloc.intervals[activeIndices[k]];
            if (act.endPos < cur.startPos) {
                alloc.regDesc.unbind(act.assignedReg, act.varName);
                removeActiveAt(k);
            } else {
                ++k;
            }
        }

        // 3b. Try to allocate a free physical register
        ARM64Reg chosen = alloc.regDesc.findFreeReg(cur.crossesCall);
        if (chosen != ARM64Reg::NONE) {
            cur.assignedReg = chosen;
            cur.spilled = false;
            alloc.regDesc.bind(chosen, cur.varName, true);
            alloc.addrDesc.setRegister(cur.varName, chosen);
            insertActiveSorted(i);
            continue;
        }

        // 3c. Spill heuristic: compare cur against active interval with furthest endPos
        if (!activeIndices.empty()) {
            size_t victimPos = activeIndices.size() - 1;
            LiveInterval& victim = alloc.intervals[activeIndices[victimPos]];

            if (victim.endPos > cur.endPos) {
                // Spill victim to an 8-byte stack slot and steal its physical register
                ARM64Reg stolenReg = victim.assignedReg;
                int spillOff = allocStackSlot(8);

                victim.assignedReg = ARM64Reg::NONE;
                victim.spilled = true;
                victim.spillOffset = spillOff;

                alloc.regDesc.unbind(stolenReg, victim.varName);
                alloc.addrDesc.clearRegister(victim.varName);
                alloc.addrDesc.setStackHome(victim.varName, spillOff, 8);
                alloc.spillPlan.push_back(makeSpillStore(stolenReg, spillOff, victim.varName));
                ++alloc.spilledCount;

                removeActiveAt(victimPos);

                // Assign stolenReg to cur
                cur.assignedReg = stolenReg;
                cur.spilled = false;
                alloc.regDesc.bind(stolenReg, cur.varName, true);
                alloc.addrDesc.setRegister(cur.varName, stolenReg);
                insertActiveSorted(i);
                continue;
            }
        }

        // Spill cur directly to a stack slot (loaded on demand via SCRATCH_REG_1/2)
        int spillOff = allocStackSlot(8);
        cur.assignedReg = ARM64Reg::NONE;
        cur.spilled = true;
        cur.spillOffset = spillOff;
        alloc.addrDesc.clearRegister(cur.varName);
        alloc.addrDesc.setStackHome(cur.varName, spillOff, 8);
        alloc.spillPlan.push_back(makeSpillStore(SCRATCH_REG_1, spillOff, cur.varName));
        ++alloc.spilledCount;
    }

    // 4. Finalize 16-Byte Aligned Mach-O AArch64 Stack Frame Layout
    StackFrameLayout& frame = alloc.frame;
    frame.localsAndSpillsBytes = nextLocalOffset;
    frame.savedCalleeRegs = alloc.regDesc.usedCalleeSavedRegs();

    int alignedLocals = StackFrameLayout::alignUp(frame.localsAndSpillsBytes, 16);
    int rawCalleeBytes = static_cast<int>(frame.savedCalleeRegs.size()) * 8;
    frame.calleeSavedBytes = StackFrameLayout::alignUp(rawCalleeBytes, 16);

    frame.calleeSaveOffset = alignedLocals;
    frame.fpLrSaveOffset = alignedLocals + frame.calleeSavedBytes;
    frame.totalFrameSize = StackFrameLayout::alignUp(frame.fpLrSaveOffset + 16, 16);

    return alloc;
}

SpillInstruction RegisterAllocator::makeSpillStore(ARM64Reg srcReg,
                                                   int stackOffset,
                                                   const std::string& varName) {
    return SpillInstruction(SpillKind::Store, srcReg, stackOffset, varName);
}

SpillInstruction RegisterAllocator::makeSpillLoad(ARM64Reg dstReg,
                                                  int stackOffset,
                                                  const std::string& varName) {
    return SpillInstruction(SpillKind::Load, dstReg, stackOffset, varName);
}

} // namespace citu

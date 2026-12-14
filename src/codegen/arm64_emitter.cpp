#include "../../include/codegen/arm64_emitter.hpp"
#include "../../include/optimizer/local_optimizer.hpp"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace citu {

// ============================================================================
// ARM64Insn Formatting
// ============================================================================
std::string ARM64Insn::format() const {
    if (kind == ARM64InsnKind::Blank) return "";
    if (kind == ARM64InsnKind::Label) return rawText + ":";
    if (kind == ARM64InsnKind::Directive) return "    " + rawText;
    if (kind == ARM64InsnKind::Comment) return "    ; " + rawText;

    std::ostringstream out;
    out << "    " << mnemonic;
    if (!op1.empty()) {
        out << " " << op1;
        if (!op2.empty()) {
            out << ", " << op2;
            if (!op3.empty()) {
                out << ", " << op3;
                if (!op4.empty()) {
                    out << ", " << op4;
                }
            }
        }
    }
    return out.str();
}

std::string PeepholeStats::summary() const {
    std::ostringstream out;
    out << redundantLoadsEliminated << " redundant loads eliminated, "
        << loadToMoveRewrites << " load-to-mov rewrites, "
        << redundantMovesEliminated << " redundant moves eliminated, "
        << fallthroughBranchesEliminated << " fallthrough branches removed, "
        << noopArithEliminated << " no-op arith removed";
    return out.str();
}

// ============================================================================
// Constant Pools & Static Data
// ============================================================================
std::string ARM64Emitter::internString(const std::string& quotedLiteral) {
    for (size_t i = 0; i < stringPool_.size(); ++i) {
        if (stringPool_[i].literal == quotedLiteral) {
            return stringPool_[i].label;
        }
    }
    std::string label = "L_.str." + std::to_string(stringPool_.size());
    stringPool_.push_back(StringConstEntry(label, quotedLiteral));
    return label;
}

std::string ARM64Emitter::internFloat(double val) {
    uint64_t valBits = 0;
    std::memcpy(&valBits, &val, sizeof(double));
    for (size_t i = 0; i < floatPool_.size(); ++i) {
        uint64_t curBits = 0;
        std::memcpy(&curBits, &floatPool_[i].value, sizeof(double));
        if (curBits == valBits) {
            return floatPool_[i].label;
        }
    }
    std::string label = "L_.flt." + std::to_string(floatPool_.size());
    floatPool_.push_back(FloatConstEntry(label, val));
    return label;
}

void ARM64Emitter::registerStaticVar(const std::string& label, int byteSize,
                                     const std::string& initVal) {
    for (size_t i = 0; i < staticData_.size(); ++i) {
        if (staticData_[i].label == label) {
            if (staticData_[i].initVal == "0" && initVal != "0") {
                staticData_[i].initVal = initVal;
            }
            return;
        }
    }
    staticData_.push_back(StaticDataEntry(label, byteSize < 8 ? 8 : byteSize, initVal));
}

// ============================================================================
// Float Type Propagation Helpers (for Mixed int/float Math & Struct Fields)
// ============================================================================
void ARM64Emitter::markFloatVar(const std::string& name) {
    if (name.empty()) return;
    for (size_t i = 0; i < floatVarsInFunc_.size(); ++i) {
        if (floatVarsInFunc_[i] == name) return;
    }
    floatVarsInFunc_.push_back(name);
}

bool ARM64Emitter::isFloatVar(const std::string& name) const {
    for (size_t i = 0; i < floatVarsInFunc_.size(); ++i) {
        if (floatVarsInFunc_[i] == name) return true;
    }
    return false;
}

bool ARM64Emitter::isFloatOperand(const std::string& opnd) const {
    double dv = 0.0;
    if (LocalOptimizer::isFloatLiteral(opnd, dv)) return true;
    return isFloatVar(opnd);
}

std::string ARM64Emitter::resolveAggregateFieldType(const std::string& baseName,
                                                    int byteOffset,
                                                    const FunctionAllocation& alloc,
                                                    const SymbolTable* symtab) const {
    const AddressEntry* ae = alloc.addrDesc.find(baseName);
    if (ae == nullptr) return "int";
    if (symtab != nullptr && symtab->globalScope() != nullptr) {
        const SymbolEntry* stSym = symtab->globalScope()->lookupLocal(ae->dataType);
        if (stSym != nullptr && stSym->category == SymbolCategory::StructType &&
            stSym->memberScope != nullptr) {
            const NodeList<std::string>& members = stSym->memberScope->insertionOrder();
            for (size_t i = 0; i < members.size(); ++i) {
                const SymbolEntry* m = stSym->memberScope->lookupLocal(members[i]);
                if (m != nullptr && m->memoryOffset == byteOffset) {
                    return m->dataType;
                }
            }
        }
    }
    return ae->dataType.empty() ? "int" : ae->dataType;
}

void ARM64Emitter::initFloatVarTracking(const CFG* cfg,
                                        const FunctionAllocation& alloc,
                                        const SymbolTable* symtab) {
    floatVarsInFunc_.clear();

    // Seed from SymbolTable-populated AddressDescriptor entries
    const NodeList<AddressEntry>& entries = alloc.addrDesc.entries();
    for (size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].dataType == "float" && !entries[i].isAggregate) {
            markFloatVar(entries[i].varName);
        }
    }

    if (cfg == nullptr) return;

    // Propagate floatness through temporaries inside this function
    bool changed = true;
    int iter = 0;
    const NodeList<BasicBlock*>& blocks = cfg->blocks();
    while (changed && iter < 8) {
        changed = false;
        ++iter;
        for (size_t b = 0; b < blocks.size(); ++b) {
            const NodeList<Quadruple>& insns = blocks[b]->instructions();
            for (size_t i = 0; i < insns.size(); ++i) {
                const Quadruple& q = insns[i];
                if (q.result.empty() || isFloatVar(q.result)) continue;

                bool resultIsFloat = false;
                if (q.op == "=" || q.op == "neg") {
                    resultIsFloat = isFloatOperand(q.arg1);
                } else if (q.op == "+" || q.op == "-" || q.op == "*" || q.op == "/") {
                    resultIsFloat = isFloatOperand(q.arg1) || isFloatOperand(q.arg2);
                } else if (q.op == "=[]") {
                    long long constOff = -1;
                    if (LocalOptimizer::isIntLiteral(q.arg2, constOff)) {
                        resultIsFloat = (resolveAggregateFieldType(q.arg1, static_cast<int>(constOff), alloc, symtab) == "float");
                    } else {
                        const AddressEntry* ae = alloc.addrDesc.find(q.arg1);
                        resultIsFloat = (ae != nullptr && ae->dataType == "float");
                    }
                } else if (q.op == "CALL") {
                    if (q.arg1 == "__citu_input_float") {
                        resultIsFloat = true;
                    } else if (symtab != nullptr && symtab->globalScope() != nullptr) {
                        const SymbolEntry* fn = symtab->globalScope()->lookupLocal(q.arg1);
                        if (fn != nullptr && fn->returnType == "float") {
                            resultIsFloat = true;
                        }
                    }
                }

                if (resultIsFloat) {
                    markFloatVar(q.result);
                    changed = true;
                }
            }
        }
    }
}

// ============================================================================
// Label, Condition & Immediate Helpers
// ============================================================================
std::string ARM64Emitter::blockAsmLabel(const std::string& funcName,
                                        const std::string& blkLabel) {
    return "L_" + funcName + "_" + blkLabel;
}

std::string ARM64Emitter::mapCondition(const std::string& relOp) {
    if (relOp == "==") return "eq";
    if (relOp == "!=") return "ne";
    if (relOp == "<")  return "lt";
    if (relOp == "<=") return "le";
    if (relOp == ">")  return "gt";
    if (relOp == ">=") return "ge";
    return "ne";
}

std::string ARM64Emitter::invertCondition(const std::string& relOp) {
    if (relOp == "==") return "ne";
    if (relOp == "!=") return "eq";
    if (relOp == "<")  return "ge";
    if (relOp == "<=") return "gt";
    if (relOp == ">")  return "le";
    if (relOp == ">=") return "lt";
    return "eq";
}

bool ARM64Emitter::parseCharLiteral(const std::string& s, long long& outCode) {
    if (s.size() < 3 || s.front() != '\'' || s.back() != '\'') return false;
    if (s.size() == 3) {
        outCode = static_cast<unsigned char>(s[1]);
        return true;
    }
    if (s.size() == 4 && s[1] == '\\') {
        switch (s[2]) {
            case 'n':  outCode = '\n'; return true;
            case 't':  outCode = '\t'; return true;
            case 'r':  outCode = '\r'; return true;
            case '0':  outCode = '\0'; return true;
            case '\\': outCode = '\\'; return true;
            case '\'': outCode = '\''; return true;
            case '"':  outCode = '"';  return true;
            default:   return false;
        }
    }
    return false;
}

void ARM64Emitter::emitLoadImmediate(NodeList<ARM64Insn>& out,
                                     ARM64Reg dst,
                                     long long imm) const {
    const std::string r = arm64RegName64(dst);
    if (imm >= -65535 && imm <= 65535) {
        out.push_back(ARM64Insn::makeOp("mov", r, "#" + std::to_string(imm)));
        return;
    }
    uint64_t u = static_cast<uint64_t>(imm);
    uint16_t p0 = static_cast<uint16_t>(u & 0xFFFFu);
    uint16_t p1 = static_cast<uint16_t>((u >> 16) & 0xFFFFu);
    uint16_t p2 = static_cast<uint16_t>((u >> 32) & 0xFFFFu);
    uint16_t p3 = static_cast<uint16_t>((u >> 48) & 0xFFFFu);
    out.push_back(ARM64Insn::makeOp("movz", r, "#" + std::to_string(p0)));
    if (p1 != 0) out.push_back(ARM64Insn::makeOp("movk", r, "#" + std::to_string(p1), "lsl #16"));
    if (p2 != 0) out.push_back(ARM64Insn::makeOp("movk", r, "#" + std::to_string(p2), "lsl #32"));
    if (p3 != 0) out.push_back(ARM64Insn::makeOp("movk", r, "#" + std::to_string(p3), "lsl #48"));
}

void ARM64Emitter::emitLoadOperand(NodeList<ARM64Insn>& out,
                                   const std::string& opnd,
                                   ARM64Reg targetReg,
                                   const FunctionAllocation& alloc) {
    const std::string dst = arm64RegName64(targetReg);
    long long iv = 0;
    double dv = 0.0;
    bool bv = false;

    if (LocalOptimizer::isIntLiteral(opnd, iv)) {
        emitLoadImmediate(out, targetReg, iv);
        return;
    }
    if (LocalOptimizer::isBoolLiteral(opnd, bv)) {
        out.push_back(ARM64Insn::makeOp("mov", dst, bv ? "#1" : "#0"));
        return;
    }
    if (parseCharLiteral(opnd, iv)) {
        emitLoadImmediate(out, targetReg, iv);
        return;
    }
    if (LocalOptimizer::isFloatLiteral(opnd, dv)) {
        std::string fltLabel = internFloat(dv);
        out.push_back(ARM64Insn::makeOp("adrp", dst, fltLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("ldr", dst, "[" + dst, fltLabel + "@PAGEOFF]"));
        return;
    }
    if (!opnd.empty() && opnd.front() == '"') {
        std::string strLabel = internString(opnd);
        out.push_back(ARM64Insn::makeOp("adrp", dst, strLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", dst, dst, strLabel + "@PAGEOFF"));
        return;
    }

    const AddressEntry* ae = alloc.addrDesc.find(opnd);
    if (ae != nullptr) {
        if (ae->isStatic) {
            registerStaticVar(ae->staticLabel, ae->byteSize);
            out.push_back(ARM64Insn::makeOp("adrp", dst, ae->staticLabel + "@PAGE"));
            out.push_back(ARM64Insn::makeOp("ldr", dst, "[" + dst, ae->staticLabel + "@PAGEOFF]"));
            return;
        }
        if (ae->isAggregate) {
            out.push_back(ARM64Insn::makeOp("add", dst, "sp", "#" + std::to_string(ae->stackOffset)));
            return;
        }
        if (ae->inReg && ae->reg != ARM64Reg::NONE) {
            if (ae->reg != targetReg) {
                out.push_back(ARM64Insn::makeOp("mov", dst, arm64RegName64(ae->reg)));
            }
            return;
        }
        if (ae->inMemory && ae->stackOffset >= 0) {
            out.push_back(ARM64Insn::makeOp("ldr", dst, "[sp", "#" + std::to_string(ae->stackOffset) + "]"));
            return;
        }
    }

    out.push_back(ARM64Insn::makeOp("mov", dst, "#0"));
}

ARM64Reg ARM64Emitter::ensureOperandInReg(NodeList<ARM64Insn>& out,
                                          const std::string& opnd,
                                          ARM64Reg scratchFallback,
                                          const FunctionAllocation& alloc) {
    const AddressEntry* ae = alloc.addrDesc.find(opnd);
    if (ae != nullptr && !ae->isStatic && !ae->isAggregate &&
        ae->inReg && ae->reg != ARM64Reg::NONE) {
        return ae->reg;
    }
    emitLoadOperand(out, opnd, scratchFallback, alloc);
    return scratchFallback;
}

ARM64Reg ARM64Emitter::destinationRegFor(const std::string& varName,
                                         ARM64Reg scratchFallback,
                                         const FunctionAllocation& alloc) const {
    const AddressEntry* ae = alloc.addrDesc.find(varName);
    if (ae != nullptr && !ae->isStatic && !ae->isAggregate &&
        ae->inReg && ae->reg != ARM64Reg::NONE) {
        return ae->reg;
    }
    return scratchFallback;
}

void ARM64Emitter::emitStoreResult(NodeList<ARM64Insn>& out,
                                   const std::string& varName,
                                   ARM64Reg srcReg,
                                   const FunctionAllocation& alloc) {
    const AddressEntry* ae = alloc.addrDesc.find(varName);
    if (ae == nullptr) return;

    if (ae->isStatic) {
        registerStaticVar(ae->staticLabel, ae->byteSize);
        ARM64Reg addrScratch = (srcReg == ARM64Reg::X16) ? ARM64Reg::X17 : ARM64Reg::X16;
        const std::string aReg = arm64RegName64(addrScratch);
        out.push_back(ARM64Insn::makeOp("adrp", aReg, ae->staticLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("str", arm64RegName64(srcReg),
                                        "[" + aReg, ae->staticLabel + "@PAGEOFF]"));
        return;
    }
    if (ae->inReg && ae->reg != ARM64Reg::NONE) {
        if (ae->reg != srcReg) {
            out.push_back(ARM64Insn::makeOp("mov", arm64RegName64(ae->reg), arm64RegName64(srcReg)));
        }
        return;
    }
    if (ae->inMemory && ae->stackOffset >= 0) {
        out.push_back(ARM64Insn::makeOp("str", arm64RegName64(srcReg),
                                        "[sp", "#" + std::to_string(ae->stackOffset) + "]"));
    }
}

// ============================================================================
// Mach-O Prologue & Epilogue
// ============================================================================
void ARM64Emitter::emitPrologue(NodeList<ARM64Insn>& out,
                                const CFG* cfg,
                                const FunctionAllocation& alloc,
                                const SymbolTable* /*symtab*/) {
    const StackFrameLayout& frame = alloc.frame;

    out.push_back(ARM64Insn::makeDirective(".globl _" + cfg->functionName()));
    out.push_back(ARM64Insn::makeDirective(".p2align 2"));
    out.push_back(ARM64Insn::makeLabel("_" + cfg->functionName()));

    // Allocate 16-byte aligned stack frame
    if (frame.totalFrameSize <= 4095) {
        out.push_back(ARM64Insn::makeOp("sub", "sp", "sp",
                                        "#" + std::to_string(frame.totalFrameSize)));
    } else {
        emitLoadImmediate(out, ARM64Reg::X16, frame.totalFrameSize);
        out.push_back(ARM64Insn::makeOp("sub", "sp", "sp", "x16"));
    }

    // Save frame pointer (x29) and link register (x30)
    out.push_back(ARM64Insn::makeOp("stp", "x29", "x30",
                                    "[sp", "#" + std::to_string(frame.fpLrSaveOffset) + "]"));
    out.push_back(ARM64Insn::makeOp("add", "x29", "sp",
                                    "#" + std::to_string(frame.fpLrSaveOffset)));

    // Save used callee-saved registers (x19..x28) in pairs
    int csOff = frame.calleeSaveOffset;
    size_t i = 0;
    while (i < frame.savedCalleeRegs.size()) {
        if (i + 1 < frame.savedCalleeRegs.size()) {
            out.push_back(ARM64Insn::makeOp("stp",
                                            arm64RegName64(frame.savedCalleeRegs[i]),
                                            arm64RegName64(frame.savedCalleeRegs[i + 1]),
                                            "[sp", "#" + std::to_string(csOff) + "]"));
            csOff += 16;
            i += 2;
        } else {
            out.push_back(ARM64Insn::makeOp("str",
                                            arm64RegName64(frame.savedCalleeRegs[i]),
                                            "[sp", "#" + std::to_string(csOff) + "]"));
            csOff += 8;
            i += 1;
        }
    }

    // Move incoming ABI arguments (x0..x7 for int/ptr, d0..d7 for float) to allocated homes
    int gpIdx = 0;
    int fpIdx = 0;
    const NodeList<std::string>& params = cfg->paramNames();
    for (size_t p = 0; p < params.size(); ++p) {
        const std::string& pName = params[p];
        if (isFloatVar(pName) && fpIdx < 8) {
            ARM64Reg dst = destinationRegFor(pName, ARM64Reg::X16, alloc);
            out.push_back(ARM64Insn::makeOp("fmov", arm64RegName64(dst),
                                            "d" + std::to_string(fpIdx)));
            emitStoreResult(out, pName, dst, alloc);
            ++fpIdx;
        } else if (gpIdx < 8) {
            ARM64Reg abiReg = static_cast<ARM64Reg>(gpIdx);
            emitStoreResult(out, pName, abiReg, alloc);
            ++gpIdx;
        }
    }
}

void ARM64Emitter::emitEpilogue(NodeList<ARM64Insn>& out,
                                const FunctionAllocation& alloc) {
    const StackFrameLayout& frame = alloc.frame;

    // Restore callee-saved registers
    int csOff = frame.calleeSaveOffset;
    size_t i = 0;
    while (i < frame.savedCalleeRegs.size()) {
        if (i + 1 < frame.savedCalleeRegs.size()) {
            out.push_back(ARM64Insn::makeOp("ldp",
                                            arm64RegName64(frame.savedCalleeRegs[i]),
                                            arm64RegName64(frame.savedCalleeRegs[i + 1]),
                                            "[sp", "#" + std::to_string(csOff) + "]"));
            csOff += 16;
            i += 2;
        } else {
            out.push_back(ARM64Insn::makeOp("ldr",
                                            arm64RegName64(frame.savedCalleeRegs[i]),
                                            "[sp", "#" + std::to_string(csOff) + "]"));
            csOff += 8;
            i += 1;
        }
    }

    // Restore x29 (fp) & x30 (lr) and release stack frame
    out.push_back(ARM64Insn::makeOp("ldp", "x29", "x30",
                                    "[sp", "#" + std::to_string(frame.fpLrSaveOffset) + "]"));
    if (frame.totalFrameSize <= 4095) {
        out.push_back(ARM64Insn::makeOp("add", "sp", "sp",
                                        "#" + std::to_string(frame.totalFrameSize)));
    } else {
        emitLoadImmediate(out, ARM64Reg::X16, frame.totalFrameSize);
        out.push_back(ARM64Insn::makeOp("add", "sp", "sp", "x16"));
    }
    out.push_back(ARM64Insn::makeOp("ret"));
}

// ============================================================================
// Indexed Memory Accesses (Multidimensional Arrays with LSL #2/#3 + Structs)
// ============================================================================
void ARM64Emitter::emitIndexedStore(NodeList<ARM64Insn>& out,
                                    const std::string& baseName,
                                    const std::string& offsetOpnd,
                                    const std::string& valueOpnd,
                                    const std::string& scaledIdxVar,
                                    int scaleShift,
                                    const FunctionAllocation& alloc,
                                    const SymbolTable* symtab) {
    const AddressEntry* baseEntry = alloc.addrDesc.find(baseName);
    int baseOff = (baseEntry != nullptr && baseEntry->stackOffset >= 0) ? baseEntry->stackOffset : 0;

    long long constByteOff = -1;
    bool isConstOff = LocalOptimizer::isIntLiteral(offsetOpnd, constByteOff);
    std::string elemType = isConstOff
                               ? resolveAggregateFieldType(baseName, static_cast<int>(constByteOff), alloc, symtab)
                               : (baseEntry != nullptr ? baseEntry->dataType : "int");

    ARM64Reg valReg = ensureOperandInReg(out, valueOpnd, ARM64Reg::X17, alloc);

    if (isConstOff) {
        int totalOff = baseOff + static_cast<int>(constByteOff);
        if (elemType == "float") {
            out.push_back(ARM64Insn::makeOp("fmov", "d0", arm64RegName64(valReg)));
            out.push_back(ARM64Insn::makeOp("fcvt", "s0", "d0"));
            out.push_back(ARM64Insn::makeOp("str", "s0", "[sp", "#" + std::to_string(totalOff) + "]"));
        } else if (elemType == "bool" || elemType == "char") {
            out.push_back(ARM64Insn::makeOp("strb", arm64RegName32(valReg),
                                            "[sp", "#" + std::to_string(totalOff) + "]"));
        } else {
            out.push_back(ARM64Insn::makeOp("str", arm64RegName32(valReg),
                                            "[sp", "#" + std::to_string(totalOff) + "]"));
        }
        return;
    }

    // Dynamic offset: compute base address in x16, then use ARM64 scaled [x16, xIdx, lsl #k]
    out.push_back(ARM64Insn::makeOp("add", "x16", "sp", "#" + std::to_string(baseOff)));

    // Keep value safe in x8 if both valReg and index would contend for x17
    ARM64Reg safeValReg = valReg;
    if (safeValReg == ARM64Reg::X17 || safeValReg == ARM64Reg::X16) {
        out.push_back(ARM64Insn::makeOp("mov", "x8", arm64RegName64(safeValReg)));
        safeValReg = ARM64Reg::X8;
    }

    if (!scaledIdxVar.empty() && scaleShift > 0) {
        // Hardware scaled addressing mode: [x16, xIdx, lsl #2] (or #3)
        ARM64Reg idxReg = ensureOperandInReg(out, scaledIdxVar, ARM64Reg::X17, alloc);
        std::string shiftExpr = "lsl #" + std::to_string(scaleShift) + "]";
        if (elemType == "float") {
            out.push_back(ARM64Insn::makeOp("fmov", "d0", arm64RegName64(safeValReg)));
            out.push_back(ARM64Insn::makeOp("fcvt", "s0", "d0"));
            out.push_back(ARM64Insn::makeOp("str", "s0", "[x16", arm64RegName64(idxReg), shiftExpr));
        } else if (elemType == "bool" || elemType == "char") {
            out.push_back(ARM64Insn::makeOp("strb", arm64RegName32(safeValReg),
                                            "[x16", arm64RegName64(idxReg), shiftExpr));
        } else {
            out.push_back(ARM64Insn::makeOp("str", arm64RegName32(safeValReg),
                                            "[x16", arm64RegName64(idxReg), shiftExpr));
        }
    } else {
        ARM64Reg offReg = ensureOperandInReg(out, offsetOpnd, ARM64Reg::X17, alloc);
        if (elemType == "float") {
            out.push_back(ARM64Insn::makeOp("fmov", "d0", arm64RegName64(safeValReg)));
            out.push_back(ARM64Insn::makeOp("fcvt", "s0", "d0"));
            out.push_back(ARM64Insn::makeOp("str", "s0", "[x16", arm64RegName64(offReg) + "]"));
        } else if (elemType == "bool" || elemType == "char") {
            out.push_back(ARM64Insn::makeOp("strb", arm64RegName32(safeValReg),
                                            "[x16", arm64RegName64(offReg) + "]"));
        } else {
            out.push_back(ARM64Insn::makeOp("str", arm64RegName32(safeValReg),
                                            "[x16", arm64RegName64(offReg) + "]"));
        }
    }
}

void ARM64Emitter::emitIndexedLoad(NodeList<ARM64Insn>& out,
                                   const std::string& dstVar,
                                   const std::string& baseName,
                                   const std::string& offsetOpnd,
                                   const std::string& scaledIdxVar,
                                   int scaleShift,
                                   const FunctionAllocation& alloc,
                                   const SymbolTable* symtab) {
    const AddressEntry* baseEntry = alloc.addrDesc.find(baseName);
    int baseOff = (baseEntry != nullptr && baseEntry->stackOffset >= 0) ? baseEntry->stackOffset : 0;

    long long constByteOff = -1;
    bool isConstOff = LocalOptimizer::isIntLiteral(offsetOpnd, constByteOff);
    std::string elemType = isConstOff
                               ? resolveAggregateFieldType(baseName, static_cast<int>(constByteOff), alloc, symtab)
                               : (baseEntry != nullptr ? baseEntry->dataType : "int");

    ARM64Reg dstReg = destinationRegFor(dstVar, ARM64Reg::X16, alloc);

    if (isConstOff) {
        int totalOff = baseOff + static_cast<int>(constByteOff);
        if (elemType == "float") {
            out.push_back(ARM64Insn::makeOp("ldr", "s0", "[sp", "#" + std::to_string(totalOff) + "]"));
            out.push_back(ARM64Insn::makeOp("fcvt", "d0", "s0"));
            out.push_back(ARM64Insn::makeOp("fmov", arm64RegName64(dstReg), "d0"));
        } else if (elemType == "bool" || elemType == "char") {
            out.push_back(ARM64Insn::makeOp("ldrb", arm64RegName32(dstReg),
                                            "[sp", "#" + std::to_string(totalOff) + "]"));
        } else {
            out.push_back(ARM64Insn::makeOp("ldrsw", arm64RegName64(dstReg),
                                            "[sp", "#" + std::to_string(totalOff) + "]"));
        }
        emitStoreResult(out, dstVar, dstReg, alloc);
        return;
    }

    out.push_back(ARM64Insn::makeOp("add", "x16", "sp", "#" + std::to_string(baseOff)));

    if (!scaledIdxVar.empty() && scaleShift > 0) {
        ARM64Reg idxReg = ensureOperandInReg(out, scaledIdxVar, ARM64Reg::X17, alloc);
        std::string shiftExpr = "lsl #" + std::to_string(scaleShift) + "]";
        if (elemType == "float") {
            out.push_back(ARM64Insn::makeOp("ldr", "s0", "[x16", arm64RegName64(idxReg), shiftExpr));
            out.push_back(ARM64Insn::makeOp("fcvt", "d0", "s0"));
            out.push_back(ARM64Insn::makeOp("fmov", arm64RegName64(dstReg), "d0"));
        } else if (elemType == "bool" || elemType == "char") {
            out.push_back(ARM64Insn::makeOp("ldrb", arm64RegName32(dstReg),
                                            "[x16", arm64RegName64(idxReg), shiftExpr));
        } else {
            out.push_back(ARM64Insn::makeOp("ldrsw", arm64RegName64(dstReg),
                                            "[x16", arm64RegName64(idxReg), shiftExpr));
        }
    } else {
        ARM64Reg offReg = ensureOperandInReg(out, offsetOpnd, ARM64Reg::X17, alloc);
        if (elemType == "float") {
            out.push_back(ARM64Insn::makeOp("ldr", "s0", "[x16", arm64RegName64(offReg) + "]"));
            out.push_back(ARM64Insn::makeOp("fcvt", "d0", "s0"));
            out.push_back(ARM64Insn::makeOp("fmov", arm64RegName64(dstReg), "d0"));
        } else if (elemType == "bool" || elemType == "char") {
            out.push_back(ARM64Insn::makeOp("ldrb", arm64RegName32(dstReg),
                                            "[x16", arm64RegName64(offReg) + "]"));
        } else {
            out.push_back(ARM64Insn::makeOp("ldrsw", arm64RegName64(dstReg),
                                            "[x16", arm64RegName64(offReg) + "]"));
        }
    }

    emitStoreResult(out, dstVar, dstReg, alloc);
}

// ============================================================================
// Basic Block Instruction Selection (with Scaled-Index & Cmp+Branch Fusion)
// ============================================================================
void ARM64Emitter::emitBasicBlock(NodeList<ARM64Insn>& out,
                                  const CFG* cfg,
                                  const BasicBlock* blk,
                                  const FunctionAllocation& alloc,
                                  const SymbolTable* symtab) {
    out.push_back(ARM64Insn::makeLabel(blockAsmLabel(cfg->functionName(), blk->label())));

    const NodeList<Quadruple>& insns = blk->instructions();
    NodeList<std::string> pendingParams;

    for (size_t i = 0; i < insns.size(); ++i) {
        const Quadruple& q = insns[i];
        const std::string& op = q.op;

        // 1. Hardware Scaled-Index Fusion:
        //    tOff = idx * 4  followed immediately by  grid[tOff] = val  or  dst = grid[tOff]
        if (op == "*" && i + 1 < insns.size()) {
            long long scale = 0;
            bool rhsIsScale = LocalOptimizer::isIntLiteral(q.arg2, scale) &&
                              (scale == 4 || scale == 8);
            const Quadruple& next = insns[i + 1];
            bool feedsStore = (next.op == "[]=" && next.arg1 == q.result &&
                               next.arg2 != q.result);
            bool feedsLoad = (next.op == "=[]" && next.arg2 == q.result);
            if (rhsIsScale && (feedsStore || feedsLoad)) {
                int shift = (scale == 4) ? 2 : 3;
                if (feedsStore) {
                    emitIndexedStore(out, next.result, next.arg1, next.arg2,
                                     q.arg1, shift, alloc, symtab);
                } else {
                    emitIndexedLoad(out, next.result, next.arg1, next.arg2,
                                    q.arg1, shift, alloc, symtab);
                }
                ++i; // consumed both quadruples in a single scaled hardware instruction!
                continue;
            }
        }

        // 2. Compare + Branch Fusion:
        //    t = a < b  followed immediately by  IF_FALSE t GOTO B3  (or IF_TRUE)
        bool isRelOp = (op == "==" || op == "!=" || op == "<" ||
                        op == "<=" || op == ">" || op == ">=");
        if (isRelOp && i + 1 < insns.size()) {
            const Quadruple& next = insns[i + 1];
            if ((next.op == "IF_FALSE_GOTO" || next.op == "IF_TRUE_GOTO") &&
                next.arg1 == q.result) {
                bool fpCmp = isFloatOperand(q.arg1) || isFloatOperand(q.arg2);
                ARM64Reg lhs = ensureOperandInReg(out, q.arg1, ARM64Reg::X16, alloc);
                ARM64Reg rhs = ensureOperandInReg(out, q.arg2, ARM64Reg::X17, alloc);
                if (fpCmp) {
                    if (isFloatOperand(q.arg1))
                        out.push_back(ARM64Insn::makeOp("fmov", "d0", arm64RegName64(lhs)));
                    else
                        out.push_back(ARM64Insn::makeOp("scvtf", "d0", arm64RegName64(lhs)));
                    if (isFloatOperand(q.arg2))
                        out.push_back(ARM64Insn::makeOp("fmov", "d1", arm64RegName64(rhs)));
                    else
                        out.push_back(ARM64Insn::makeOp("scvtf", "d1", arm64RegName64(rhs)));
                    out.push_back(ARM64Insn::makeOp("fcmp", "d0", "d1"));
                } else {
                    out.push_back(ARM64Insn::makeOp("cmp", arm64RegName64(lhs), arm64RegName64(rhs)));
                }
                std::string cc = (next.op == "IF_FALSE_GOTO")
                                     ? invertCondition(op)
                                     : mapCondition(op);
                out.push_back(ARM64Insn::makeOp("b." + cc,
                                                blockAsmLabel(cfg->functionName(), next.result)));
                // Explicitly jump to the non-taken CFG successor (peephole deletes if adjacent!)
                const NodeList<BasicBlock*>& succs = blk->successors();
                for (size_t s = 0; s < succs.size(); ++s) {
                    if (succs[s] != nullptr && succs[s]->label() != next.result) {
                        out.push_back(ARM64Insn::makeOp(
                            "b", blockAsmLabel(cfg->functionName(), succs[s]->label())));
                        break;
                    }
                }
                ++i;
                continue;
            }
        }

        // 3. Unconditional & Conditional Jumps
        if (op == "GOTO") {
            out.push_back(ARM64Insn::makeOp("b", blockAsmLabel(cfg->functionName(), q.result)));
            continue;
        }
        if (op == "IF_FALSE_GOTO" || op == "IF_TRUE_GOTO") {
            ARM64Reg condReg = ensureOperandInReg(out, q.arg1, ARM64Reg::X16, alloc);
            out.push_back(ARM64Insn::makeOp("cmp", arm64RegName64(condReg), "#0"));
            out.push_back(ARM64Insn::makeOp(
                op == "IF_FALSE_GOTO" ? "b.eq" : "b.ne",
                blockAsmLabel(cfg->functionName(), q.result)));
            const NodeList<BasicBlock*>& succs = blk->successors();
            for (size_t s = 0; s < succs.size(); ++s) {
                if (succs[s] != nullptr && succs[s]->label() != q.result) {
                    out.push_back(ARM64Insn::makeOp(
                        "b", blockAsmLabel(cfg->functionName(), succs[s]->label())));
                    break;
                }
            }
            continue;
        }

        // 4. Function Parameters & Calls
        if (op == "PARAM") {
            pendingParams.push_back(q.arg1);
            continue;
        }
        if (op == "CALL") {
            // Track io.citu helper calls so standalone .s links cleanly with clang
            if (q.arg1 == "printLine") needPrintLineHelper_ = true;
            if (q.arg1 == "printDivider") needPrintDividerHelper_ = true;

            // Sub-Phase 7.3: Lower Citu built-in print/input calls to macOS _printf/_scanf ABI
            if (tryEmitBuiltinRuntimeCall(out, q.arg1, pendingParams, q.result, alloc)) {
                pendingParams.clear();
                continue;
            }

            // Marshal queued parameters into ARM64 ABI registers (x0-x7 / d0-d7)
            int gpIdx = 0;
            int fpIdx = 0;
            for (size_t p = 0; p < pendingParams.size(); ++p) {
                const std::string& pOpnd = pendingParams[p];
                if (isFloatOperand(pOpnd) && fpIdx < 8) {
                    ARM64Reg src = ensureOperandInReg(out, pOpnd, ARM64Reg::X16, alloc);
                    out.push_back(ARM64Insn::makeOp("fmov",
                                                    "d" + std::to_string(fpIdx),
                                                    arm64RegName64(src)));
                    ++fpIdx;
                } else if (gpIdx < 8) {
                    emitLoadOperand(out, pOpnd, static_cast<ARM64Reg>(gpIdx), alloc);
                    ++gpIdx;
                }
            }
            pendingParams.clear();

            out.push_back(ARM64Insn::makeOp("bl", "_" + q.arg1));

            if (!q.result.empty()) {
                if (isFloatVar(q.result)) {
                    ARM64Reg dst = destinationRegFor(q.result, ARM64Reg::X16, alloc);
                    out.push_back(ARM64Insn::makeOp("fmov", arm64RegName64(dst), "d0"));
                    emitStoreResult(out, q.result, dst, alloc);
                } else {
                    emitStoreResult(out, q.result, ARM64Reg::X0, alloc);
                }
            }
            continue;
        }

        // 5. Return Statement
        if (op == "RETURN") {
            if (!q.arg1.empty()) {
                if (cfg->returnType() == "float") {
                    ARM64Reg rv = ensureOperandInReg(out, q.arg1, ARM64Reg::X16, alloc);
                    if (isFloatOperand(q.arg1))
                        out.push_back(ARM64Insn::makeOp("fmov", "d0", arm64RegName64(rv)));
                    else
                        out.push_back(ARM64Insn::makeOp("scvtf", "d0", arm64RegName64(rv)));
                } else {
                    emitLoadOperand(out, q.arg1, ARM64Reg::X0, alloc);
                }
            }
            emitEpilogue(out, alloc);
            continue;
        }

        // 6. Memory Stores ('[]=') & Loads ('=[]')
        if (op == "[]=") {
            emitIndexedStore(out, q.result, q.arg1, q.arg2, "", 0, alloc, symtab);
            continue;
        }
        if (op == "=[]") {
            emitIndexedLoad(out, q.result, q.arg1, q.arg2, "", 0, alloc, symtab);
            continue;
        }

        // 7. Copy Assignment ('=')
        if (op == "=") {
            ARM64Reg dst = destinationRegFor(q.result, ARM64Reg::X16, alloc);
            emitLoadOperand(out, q.arg1, dst, alloc);
            emitStoreResult(out, q.result, dst, alloc);
            continue;
        }

        // 8. Unary Operators ('neg', 'not')
        if (op == "neg") {
            ARM64Reg src = ensureOperandInReg(out, q.arg1, ARM64Reg::X16, alloc);
            ARM64Reg dst = destinationRegFor(q.result, ARM64Reg::X16, alloc);
            if (isFloatOperand(q.arg1) || isFloatVar(q.result)) {
                out.push_back(ARM64Insn::makeOp("fmov", "d0", arm64RegName64(src)));
                out.push_back(ARM64Insn::makeOp("fneg", "d0", "d0"));
                out.push_back(ARM64Insn::makeOp("fmov", arm64RegName64(dst), "d0"));
            } else {
                out.push_back(ARM64Insn::makeOp("neg", arm64RegName64(dst), arm64RegName64(src)));
            }
            emitStoreResult(out, q.result, dst, alloc);
            continue;
        }
        if (op == "not") {
            ARM64Reg src = ensureOperandInReg(out, q.arg1, ARM64Reg::X16, alloc);
            ARM64Reg dst = destinationRegFor(q.result, ARM64Reg::X16, alloc);
            out.push_back(ARM64Insn::makeOp("cmp", arm64RegName64(src), "#0"));
            out.push_back(ARM64Insn::makeOp("cset", arm64RegName64(dst), "eq"));
            emitStoreResult(out, q.result, dst, alloc);
            continue;
        }

        // 9. Standalone Relational Operators ('==', '!=', '<', '<=', '>', '>=')
        if (isRelOp) {
            bool fpCmp = isFloatOperand(q.arg1) || isFloatOperand(q.arg2);
            ARM64Reg lhs = ensureOperandInReg(out, q.arg1, ARM64Reg::X16, alloc);
            ARM64Reg rhs = ensureOperandInReg(out, q.arg2, ARM64Reg::X17, alloc);
            ARM64Reg dst = destinationRegFor(q.result, ARM64Reg::X16, alloc);
            if (fpCmp) {
                if (isFloatOperand(q.arg1))
                    out.push_back(ARM64Insn::makeOp("fmov", "d0", arm64RegName64(lhs)));
                else
                    out.push_back(ARM64Insn::makeOp("scvtf", "d0", arm64RegName64(lhs)));
                if (isFloatOperand(q.arg2))
                    out.push_back(ARM64Insn::makeOp("fmov", "d1", arm64RegName64(rhs)));
                else
                    out.push_back(ARM64Insn::makeOp("scvtf", "d1", arm64RegName64(rhs)));
                out.push_back(ARM64Insn::makeOp("fcmp", "d0", "d1"));
            } else {
                out.push_back(ARM64Insn::makeOp("cmp", arm64RegName64(lhs), arm64RegName64(rhs)));
            }
            out.push_back(ARM64Insn::makeOp("cset", arm64RegName64(dst), mapCondition(op)));
            emitStoreResult(out, q.result, dst, alloc);
            continue;
        }

        // 10. Binary Arithmetic ('+', '-', '*', '/', '%')
        bool fpMath = isFloatOperand(q.arg1) || isFloatOperand(q.arg2) || isFloatVar(q.result);
        ARM64Reg lhs = ensureOperandInReg(out, q.arg1, ARM64Reg::X16, alloc);
        ARM64Reg rhs = ensureOperandInReg(out, q.arg2, ARM64Reg::X17, alloc);
        ARM64Reg dst = destinationRegFor(q.result, ARM64Reg::X16, alloc);

        if (fpMath && op != "%") {
            if (isFloatOperand(q.arg1))
                out.push_back(ARM64Insn::makeOp("fmov", "d0", arm64RegName64(lhs)));
            else
                out.push_back(ARM64Insn::makeOp("scvtf", "d0", arm64RegName64(lhs)));

            if (isFloatOperand(q.arg2))
                out.push_back(ARM64Insn::makeOp("fmov", "d1", arm64RegName64(rhs)));
            else
                out.push_back(ARM64Insn::makeOp("scvtf", "d1", arm64RegName64(rhs)));

            std::string fpMnem = "fadd";
            if (op == "-") fpMnem = "fsub";
            else if (op == "*") fpMnem = "fmul";
            else if (op == "/") fpMnem = "fdiv";

            out.push_back(ARM64Insn::makeOp(fpMnem, "d0", "d0", "d1"));
            out.push_back(ARM64Insn::makeOp("fmov", arm64RegName64(dst), "d0"));
            emitStoreResult(out, q.result, dst, alloc);
            continue;
        }

        const std::string dName = arm64RegName64(dst);
        const std::string lName = arm64RegName64(lhs);
        const std::string rName = arm64RegName64(rhs);

        if (op == "+") {
            out.push_back(ARM64Insn::makeOp("add", dName, lName, rName));
        } else if (op == "-") {
            out.push_back(ARM64Insn::makeOp("sub", dName, lName, rName));
        } else if (op == "*") {
            out.push_back(ARM64Insn::makeOp("mul", dName, lName, rName));
        } else if (op == "/") {
            out.push_back(ARM64Insn::makeOp("sdiv", dName, lName, rName));
        } else if (op == "%") {
            // ARM64 remainder: q = lhs / rhs; rem = lhs - q * rhs (msub)
            out.push_back(ARM64Insn::makeOp("sdiv", "x8", lName, rName));
            out.push_back(ARM64Insn::makeOp("msub", dName, "x8", rName, lName));
        }
        emitStoreResult(out, q.result, dst, alloc);
    }

    // If a non-exit block ended without a jump/return and has a single CFG successor,
    // emit an explicit branch (Peephole Rule 5 deletes it when the successor is adjacent)
    if (blk != cfg->exitBlock() && !blk->isTerminated()) {
        bool endedWithCondBranch = !insns.empty() &&
                                   (insns.back().op == "IF_FALSE_GOTO" ||
                                    insns.back().op == "IF_TRUE_GOTO");
        if (!endedWithCondBranch && blk->successors().size() == 1 &&
            blk->successors()[0] != nullptr) {
            out.push_back(ARM64Insn::makeOp(
                "b", blockAsmLabel(cfg->functionName(), blk->successors()[0]->label())));
        }
    }
}

// ============================================================================
// Sub-Phase 7.3: macOS Apple Silicon (Darwin AArch64) _printf / _scanf ABI
// On macOS ARM64, variadic arguments (...) to _printf and _scanf MUST be
// passed on the 16-byte-aligned stack at [sp, #0], with the format string in x0.
// ============================================================================
bool ARM64Emitter::tryEmitBuiltinRuntimeCall(NodeList<ARM64Insn>& out,
                                             const std::string& callee,
                                             const NodeList<std::string>& args,
                                             const std::string& resultVar,
                                             const FunctionAllocation& alloc) {
    // ---- Built-in print(...) helpers -> _printf ----
    if (callee == "__citu_print_endl") {
        std::string fmtLabel = internString("\"\\n\"");
        out.push_back(ARM64Insn::makeOp("adrp", "x0", fmtLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", "x0", "x0", fmtLabel + "@PAGEOFF"));
        out.push_back(ARM64Insn::makeOp("bl", "_printf"));
        return true;
    }

    if (callee == "__citu_print_int" && args.size() >= 1) {
        // Load value BEFORE adjusting sp so spilled stack offsets remain exact!
        emitLoadOperand(out, args[0], ARM64Reg::X16, alloc);
        std::string fmtLabel = internString("\"%lld\"");
        out.push_back(ARM64Insn::makeOp("sub", "sp", "sp", "#16"));
        out.push_back(ARM64Insn::makeOp("str", "x16", "[sp", "#0]"));
        out.push_back(ARM64Insn::makeOp("adrp", "x0", fmtLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", "x0", "x0", fmtLabel + "@PAGEOFF"));
        out.push_back(ARM64Insn::makeOp("bl", "_printf"));
        out.push_back(ARM64Insn::makeOp("add", "sp", "sp", "#16"));
        return true;
    }

    if (callee == "__citu_print_float" && args.size() >= 1) {
        emitLoadOperand(out, args[0], ARM64Reg::X16, alloc);
        std::string fmtLabel = internString("\"%g\"");
        out.push_back(ARM64Insn::makeOp("sub", "sp", "sp", "#16"));
        out.push_back(ARM64Insn::makeOp("str", "x16", "[sp", "#0]"));
        out.push_back(ARM64Insn::makeOp("adrp", "x0", fmtLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", "x0", "x0", fmtLabel + "@PAGEOFF"));
        out.push_back(ARM64Insn::makeOp("bl", "_printf"));
        out.push_back(ARM64Insn::makeOp("add", "sp", "sp", "#16"));
        return true;
    }

    if (callee == "__citu_print_char" && args.size() >= 1) {
        emitLoadOperand(out, args[0], ARM64Reg::X16, alloc);
        std::string fmtLabel = internString("\"%c\"");
        out.push_back(ARM64Insn::makeOp("sub", "sp", "sp", "#16"));
        out.push_back(ARM64Insn::makeOp("str", "x16", "[sp", "#0]"));
        out.push_back(ARM64Insn::makeOp("adrp", "x0", fmtLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", "x0", "x0", fmtLabel + "@PAGEOFF"));
        out.push_back(ARM64Insn::makeOp("bl", "_printf"));
        out.push_back(ARM64Insn::makeOp("add", "sp", "sp", "#16"));
        return true;
    }

    if (callee == "__citu_print_string" && args.size() >= 1) {
        emitLoadOperand(out, args[0], ARM64Reg::X16, alloc);
        std::string fmtLabel = internString("\"%s\"");
        out.push_back(ARM64Insn::makeOp("sub", "sp", "sp", "#16"));
        out.push_back(ARM64Insn::makeOp("str", "x16", "[sp", "#0]"));
        out.push_back(ARM64Insn::makeOp("adrp", "x0", fmtLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", "x0", "x0", fmtLabel + "@PAGEOFF"));
        out.push_back(ARM64Insn::makeOp("bl", "_printf"));
        out.push_back(ARM64Insn::makeOp("add", "sp", "sp", "#16"));
        return true;
    }

    if (callee == "__citu_print_bool" && args.size() >= 1) {
        emitLoadOperand(out, args[0], ARM64Reg::X8, alloc);
        std::string trueLabel = internString("\"true\"");
        std::string falseLabel = internString("\"false\"");
        std::string fmtLabel = internString("\"%s\"");
        out.push_back(ARM64Insn::makeOp("adrp", "x16", trueLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", "x16", "x16", trueLabel + "@PAGEOFF"));
        out.push_back(ARM64Insn::makeOp("adrp", "x17", falseLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", "x17", "x17", falseLabel + "@PAGEOFF"));
        out.push_back(ARM64Insn::makeOp("cmp", "x8", "#0"));
        out.push_back(ARM64Insn::makeOp("csel", "x16", "x16", "x17", "ne"));
        out.push_back(ARM64Insn::makeOp("sub", "sp", "sp", "#16"));
        out.push_back(ARM64Insn::makeOp("str", "x16", "[sp", "#0]"));
        out.push_back(ARM64Insn::makeOp("adrp", "x0", fmtLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", "x0", "x0", fmtLabel + "@PAGEOFF"));
        out.push_back(ARM64Insn::makeOp("bl", "_printf"));
        out.push_back(ARM64Insn::makeOp("add", "sp", "sp", "#16"));
        return true;
    }

    // ---- Built-in input(...) helpers -> _scanf ----
    if (callee == "__citu_input_int" || callee == "__citu_input_bool") {
        std::string fmtLabel = internString("\"%lld\"");
        out.push_back(ARM64Insn::makeOp("sub", "sp", "sp", "#32"));
        out.push_back(ARM64Insn::makeOp("str", "xzr", "[sp", "#16]"));
        out.push_back(ARM64Insn::makeOp("add", "x16", "sp", "#16"));
        out.push_back(ARM64Insn::makeOp("str", "x16", "[sp", "#0]"));
        out.push_back(ARM64Insn::makeOp("adrp", "x0", fmtLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", "x0", "x0", fmtLabel + "@PAGEOFF"));
        out.push_back(ARM64Insn::makeOp("bl", "_scanf"));
        out.push_back(ARM64Insn::makeOp("ldr", "x0", "[sp", "#16]"));
        out.push_back(ARM64Insn::makeOp("add", "sp", "sp", "#32"));
        if (callee == "__citu_input_bool") {
            out.push_back(ARM64Insn::makeOp("cmp", "x0", "#0"));
            out.push_back(ARM64Insn::makeOp("cset", "x0", "ne"));
        }
        if (!resultVar.empty()) {
            emitStoreResult(out, resultVar, ARM64Reg::X0, alloc);
        }
        return true;
    }

    if (callee == "__citu_input_float") {
        std::string fmtLabel = internString("\"%lf\"");
        out.push_back(ARM64Insn::makeOp("sub", "sp", "sp", "#32"));
        out.push_back(ARM64Insn::makeOp("str", "xzr", "[sp", "#16]"));
        out.push_back(ARM64Insn::makeOp("add", "x16", "sp", "#16"));
        out.push_back(ARM64Insn::makeOp("str", "x16", "[sp", "#0]"));
        out.push_back(ARM64Insn::makeOp("adrp", "x0", fmtLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", "x0", "x0", fmtLabel + "@PAGEOFF"));
        out.push_back(ARM64Insn::makeOp("bl", "_scanf"));
        out.push_back(ARM64Insn::makeOp("ldr", "x0", "[sp", "#16]"));
        out.push_back(ARM64Insn::makeOp("add", "sp", "sp", "#32"));
        if (!resultVar.empty()) {
            emitStoreResult(out, resultVar, ARM64Reg::X0, alloc);
        }
        return true;
    }

    if (callee == "__citu_input_char") {
        std::string fmtLabel = internString("\" %c\"");
        out.push_back(ARM64Insn::makeOp("sub", "sp", "sp", "#32"));
        out.push_back(ARM64Insn::makeOp("str", "xzr", "[sp", "#16]"));
        out.push_back(ARM64Insn::makeOp("add", "x16", "sp", "#16"));
        out.push_back(ARM64Insn::makeOp("str", "x16", "[sp", "#0]"));
        out.push_back(ARM64Insn::makeOp("adrp", "x0", fmtLabel + "@PAGE"));
        out.push_back(ARM64Insn::makeOp("add", "x0", "x0", fmtLabel + "@PAGEOFF"));
        out.push_back(ARM64Insn::makeOp("bl", "_scanf"));
        out.push_back(ARM64Insn::makeOp("ldrb", "w0", "[sp", "#16]"));
        out.push_back(ARM64Insn::makeOp("add", "sp", "sp", "#32"));
        if (!resultVar.empty()) {
            emitStoreResult(out, resultVar, ARM64Reg::X0, alloc);
        }
        return true;
    }

    return false;
}

void ARM64Emitter::emitIOHelperFunctions(const IRProgram& program) {
    // Emit standalone Mach-O helpers for io.citu prototypes when called and not defined
    if (needPrintLineHelper_ && program.findFunction("printLine") == nullptr) {
        ARM64FunctionAsm fn;
        fn.functionName = "printLine";
        std::string fmtLabel = internString("\"%s\\n\"");
        fn.instructions.push_back(ARM64Insn::makeDirective(".p2align 2"));
        fn.instructions.push_back(ARM64Insn::makeLabel("_printLine"));
        fn.instructions.push_back(ARM64Insn::makeOp("sub", "sp", "sp", "#32"));
        fn.instructions.push_back(ARM64Insn::makeOp("stp", "x29", "x30", "[sp", "#16]"));
        fn.instructions.push_back(ARM64Insn::makeOp("add", "x29", "sp", "#16"));
        fn.instructions.push_back(ARM64Insn::makeOp("str", "x0", "[sp", "#0]"));
        fn.instructions.push_back(ARM64Insn::makeOp("adrp", "x0", fmtLabel + "@PAGE"));
        fn.instructions.push_back(ARM64Insn::makeOp("add", "x0", "x0", fmtLabel + "@PAGEOFF"));
        fn.instructions.push_back(ARM64Insn::makeOp("bl", "_printf"));
        fn.instructions.push_back(ARM64Insn::makeOp("ldp", "x29", "x30", "[sp", "#16]"));
        fn.instructions.push_back(ARM64Insn::makeOp("add", "sp", "sp", "#32"));
        fn.instructions.push_back(ARM64Insn::makeOp("ret"));
        functions_.push_back(fn);
    }

    if (needPrintDividerHelper_ && program.findFunction("printDivider") == nullptr) {
        ARM64FunctionAsm fn;
        fn.functionName = "printDivider";
        std::string divLabel = internString("\"----------------------------\\n\"");
        fn.instructions.push_back(ARM64Insn::makeDirective(".p2align 2"));
        fn.instructions.push_back(ARM64Insn::makeLabel("_printDivider"));
        fn.instructions.push_back(ARM64Insn::makeOp("sub", "sp", "sp", "#16"));
        fn.instructions.push_back(ARM64Insn::makeOp("stp", "x29", "x30", "[sp", "#0]"));
        fn.instructions.push_back(ARM64Insn::makeOp("mov", "x29", "sp"));
        fn.instructions.push_back(ARM64Insn::makeOp("adrp", "x0", divLabel + "@PAGE"));
        fn.instructions.push_back(ARM64Insn::makeOp("add", "x0", "x0", divLabel + "@PAGEOFF"));
        fn.instructions.push_back(ARM64Insn::makeOp("bl", "_printf"));
        fn.instructions.push_back(ARM64Insn::makeOp("ldp", "x29", "x30", "[sp", "#0]"));
        fn.instructions.push_back(ARM64Insn::makeOp("add", "sp", "sp", "#16"));
        fn.instructions.push_back(ARM64Insn::makeOp("ret"));
        functions_.push_back(fn);
    }
}

// ============================================================================
// Sub-Phase 7.3: Hardware Peephole Optimizer
// Scans adjacent structured ARM64Insn pairs and eliminates:
//   1. STR r, [base, off] followed immediately by LDR r, [base, off]  -> delete LDR
//   2. STR r1, [base, off] followed immediately by LDR r2, [base, off] -> MOV r2, r1
//   3. Self-moves: MOV r, r  or  FMOV d, d                            -> delete
//   4. Redundant reverse moves: MOV a, b ; MOV b, a                   -> delete 2nd
//   5. Fallthrough branches: B label ; label:                         -> delete B
//   6. Zero-offset no-ops: ADD r, r, #0  or  SUB r, r, #0             -> delete
// ============================================================================
bool ARM64Emitter::runPeepholePass(NodeList<ARM64Insn>& insns, PeepholeStats& stats) {
    bool changed = false;
    NodeList<ARM64Insn> out;

    size_t i = 0;
    while (i < insns.size()) {
        const ARM64Insn& cur = insns[i];

        // Rule 3: Redundant self-move (mov xN, xN / fmov dN, dN)
        if (cur.kind == ARM64InsnKind::Instruction &&
            (cur.mnemonic == "mov" || cur.mnemonic == "fmov") &&
            !cur.op1.empty() && cur.op1 == cur.op2 && cur.op3.empty()) {
            ++stats.redundantMovesEliminated;
            changed = true;
            ++i;
            continue;
        }

        // Rule 6: Zero-offset arithmetic no-op (add xN, xN, #0 / sub xN, xN, #0)
        if (cur.kind == ARM64InsnKind::Instruction &&
            (cur.mnemonic == "add" || cur.mnemonic == "sub") &&
            cur.op1 == cur.op2 && cur.op3 == "#0" && cur.op4.empty()) {
            ++stats.noopArithEliminated;
            changed = true;
            ++i;
            continue;
        }

        // Lookahead window of 2 instructions
        if (i + 1 < insns.size()) {
            const ARM64Insn& next = insns[i + 1];

            // Rule 5: Unconditional branch to immediately following label (b L ; L:)
            if (cur.kind == ARM64InsnKind::Instruction && cur.mnemonic == "b" &&
                next.kind == ARM64InsnKind::Label && cur.op1 == next.rawText) {
                ++stats.fallthroughBranchesEliminated;
                changed = true;
                ++i;
                continue;
            }

            // Rules 1 & 2: STR followed immediately by LDR from exact same stack address
            if (cur.kind == ARM64InsnKind::Instruction && cur.mnemonic == "str" &&
                next.kind == ARM64InsnKind::Instruction && next.mnemonic == "ldr" &&
                cur.op2 == next.op2 && cur.op3 == next.op3 && cur.op4 == next.op4 &&
                !cur.op1.empty() && !next.op1.empty() &&
                cur.op1[0] == next.op1[0]) { // matching register class (x/w/s/d)
                out.push_back(cur);
                if (cur.op1 == next.op1) {
                    // Same register: delete redundant LDR completely
                    ++stats.redundantLoadsEliminated;
                    changed = true;
                } else if (cur.op1[0] == 'x' || cur.op1[0] == 'w') {
                    // Different GP register: rewrite LDR to faster reg-to-reg MOV
                    out.push_back(ARM64Insn::makeOp("mov", next.op1, cur.op1));
                    ++stats.loadToMoveRewrites;
                    changed = true;
                } else {
                    // FP register: rewrite LDR to faster FMOV
                    out.push_back(ARM64Insn::makeOp("fmov", next.op1, cur.op1));
                    ++stats.loadToMoveRewrites;
                    changed = true;
                }
                i += 2;
                continue;
            }

            // Rule 4: Back-to-back reverse move (mov xA, xB ; mov xB, xA)
            if (cur.kind == ARM64InsnKind::Instruction && cur.mnemonic == "mov" &&
                next.kind == ARM64InsnKind::Instruction && next.mnemonic == "mov" &&
                cur.op3.empty() && next.op3.empty() &&
                cur.op1 == next.op2 && cur.op2 == next.op1) {
                out.push_back(cur);
                ++stats.redundantMovesEliminated;
                changed = true;
                i += 2;
                continue;
            }
        }

        out.push_back(cur);
        ++i;
    }

    if (changed) {
        insns.clear();
        for (size_t k = 0; k < out.size(); ++k) {
            insns.push_back(out[k]);
        }
    }
    return changed;
}

void ARM64Emitter::runPeepholeOptimizer() {
    for (size_t f = 0; f < functions_.size(); ++f) {
        int iter = 0;
        while (iter < 8 && runPeepholePass(functions_[f].instructions, peepholeStats_)) {
            ++iter;
        }
    }
}

// ============================================================================
// Program-Level Emission & Formatting
// ============================================================================
void ARM64Emitter::emitProgram(const IRProgram& program,
                               const SymbolTable* symtab,
                               bool runPeephole) {
    functions_.clear();
    stringPool_.clear();
    floatPool_.clear();
    staticData_.clear();
    peepholeStats_ = PeepholeStats();
    needPrintLineHelper_ = false;
    needPrintDividerHelper_ = false;

    const NodeList<CFG*>& cfgs = program.functions();
    for (size_t f = 0; f < cfgs.size(); ++f) {
        const CFG* cfg = cfgs[f];
        if (cfg == nullptr) continue;

        ARM64FunctionAsm fnAsm;
        fnAsm.functionName = cfg->functionName();
        fnAsm.allocation = allocator_.allocateFunction(cfg, symtab);

        // Pre-register persistent static locals with their load-time initializers
        const NodeList<std::string>& pers = cfg->persistentVars();
        for (size_t p = 0; p < pers.size(); ++p) {
            const AddressEntry* ae = fnAsm.allocation.addrDesc.find(pers[p]);
            if (ae != nullptr && ae->isStatic) {
                registerStaticVar(ae->staticLabel, ae->byteSize,
                                  cfg->getPersistentInitVal(pers[p]));
            }
        }

        initFloatVarTracking(cfg, fnAsm.allocation, symtab);

        emitPrologue(fnAsm.instructions, cfg, fnAsm.allocation, symtab);

        const NodeList<BasicBlock*>& blocks = cfg->blocks();
        for (size_t b = 0; b < blocks.size(); ++b) {
            emitBasicBlock(fnAsm.instructions, cfg, blocks[b], fnAsm.allocation, symtab);
        }

        functions_.push_back(fnAsm);
    }

    emitIOHelperFunctions(program);

    if (runPeephole) {
        runPeepholeOptimizer();
    }
}

const ARM64FunctionAsm* ARM64Emitter::findFunction(const std::string& name) const {
    for (size_t i = 0; i < functions_.size(); ++i) {
        if (functions_[i].functionName == name) {
            return &functions_[i];
        }
    }
    return nullptr;
}

std::string ARM64Emitter::formatAssembly(const std::string& sourceFileName) const {
    std::ostringstream out;
    out << "; Citu Compiler — Apple Silicon (macOS AArch64 / Mach-O) Assembly\n";
    if (!sourceFileName.empty()) {
        out << "; source: " << sourceFileName << "\n";
    }
    out << "; peephole: " << peepholeStats_.summary() << "\n";
    out << "    .section __TEXT,__text,regular,pure_instructions\n\n";

    for (size_t f = 0; f < functions_.size(); ++f) {
        const ARM64FunctionAsm& fn = functions_[f];
        for (size_t i = 0; i < fn.instructions.size(); ++i) {
            out << fn.instructions[i].format() << "\n";
        }
        if (f + 1 < functions_.size()) {
            out << "\n";
        }
    }

    if (!floatPool_.empty()) {
        out << "\n    .section __TEXT,__const\n";
        out << "    .p2align 3\n";
        for (size_t i = 0; i < floatPool_.size(); ++i) {
            out << floatPool_[i].label << ":\n";
            out << "    .double " << std::setprecision(17) << floatPool_[i].value << "\n";
        }
    }

    if (!stringPool_.empty()) {
        out << "\n    .section __TEXT,__cstring,cstring_literals\n";
        for (size_t i = 0; i < stringPool_.size(); ++i) {
            out << stringPool_[i].label << ":\n";
            out << "    .asciz " << stringPool_[i].literal << "\n";
        }
    }

    if (!staticData_.empty()) {
        out << "\n    .section __DATA,__data\n";
        out << "    .p2align 3\n";
        for (size_t i = 0; i < staticData_.size(); ++i) {
            out << staticData_[i].label << ":\n";
            const std::string& init = staticData_[i].initVal;
            double dv = 0.0;
            long long iv = 0;
            if (init.find('.') != std::string::npos && LocalOptimizer::isFloatLiteral(init, dv)) {
                out << "    .double " << std::setprecision(17) << dv << "\n";
            } else if (init == "true") {
                out << "    .quad 1\n";
            } else if (init == "false") {
                out << "    .quad 0\n";
            } else if (LocalOptimizer::isIntLiteral(init, iv)) {
                out << "    .quad " << iv << "\n";
            } else if (parseCharLiteral(init, iv)) {
                out << "    .quad " << iv << "\n";
            } else {
                out << "    .quad 0\n";
            }
        }
    }

    out << "\n.subsections_via_symbols\n";
    return out.str();
}

bool ARM64Emitter::writeAssemblyFile(const std::string& sourceFileName,
                                     const std::string& outputPath,
                                     ErrorList& errors) const {
    std::ofstream out(outputPath);
    if (!out.is_open()) {
        errors.reportError(ErrorPhase::Semantic, outputPath, 1, 1,
                           "unable to write assembly file '" + outputPath + "'");
        return false;
    }
    out << formatAssembly(sourceFileName);
    return true;
}

} // namespace citu

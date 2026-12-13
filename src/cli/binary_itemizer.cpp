#include "../../include/cli/binary_itemizer.hpp"

#include <fstream>
#include <iomanip>
#include <sstream>

namespace citu {

InsnCategory BinaryItemizer::classifyMnemonic(const std::string& m) {
    if (m == "add" || m == "sub" || m == "mul" || m == "sdiv" || m == "msub" ||
        m == "neg" || m == "fadd" || m == "fsub" || m == "fmul" || m == "fdiv" ||
        m == "fneg" || m == "scvtf" || m == "fcvt") {
        return InsnCategory::ALU;
    }
    if (m == "ldr" || m == "ldrsw" || m == "ldrb" || m == "str" || m == "strb" ||
        m == "stp" || m == "ldp" || m == "adrp") {
        return InsnCategory::Memory;
    }
    if (m == "b" || m == "b.eq" || m == "b.ne" || m == "b.lt" || m == "b.le" ||
        m == "b.gt" || m == "b.ge" || m == "cmp" || m == "fcmp" ||
        m == "cset" || m == "csel" || m == "ret") {
        return InsnCategory::Branch;
    }
    if (m == "bl") {
        return InsnCategory::Call;
    }
    if (m == "mov" || m == "movz" || m == "movk" || m == "fmov") {
        return InsnCategory::Move;
    }
    return InsnCategory::Other;
}

long long BinaryItemizer::queryFileSizeBytes(const std::string& path) {
    if (path.empty()) return -1;
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return -1;
    std::streampos pos = in.tellg();
    if (pos < 0) return -1;
    return static_cast<long long>(pos);
}

int BinaryItemizer::measureUnescapedCStringBytes(const std::string& quotedLiteral) {
    if (quotedLiteral.size() < 2) return 1;
    size_t start = (quotedLiteral.front() == '"') ? 1 : 0;
    size_t end = (quotedLiteral.back() == '"') ? (quotedLiteral.size() - 1) : quotedLiteral.size();
    int bytes = 0;
    for (size_t i = start; i < end; ++i) {
        if (quotedLiteral[i] == '\\' && i + 1 < end) {
            ++i;
        }
        ++bytes;
    }
    return bytes + 1; // +1 for NUL terminator
}

void BinaryItemizer::addUniqueSymbol(NodeList<LayoutItem>& list, const LayoutItem& item) {
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].name == item.name) return;
    }
    list.push_back(item);
}

BinaryLayoutReport BinaryItemizer::analyze(const ARM64Emitter& emitter,
                                           const std::string& sourceFile,
                                           int optLevel,
                                           const std::string& binaryPath) {
    BinaryLayoutReport report;
    report.sourceFile = sourceFile;
    report.binaryPath = binaryPath;
    report.optLevel = optLevel;

    // 1. Itemize instructions and symbols across every emitted function
    const NodeList<ARM64FunctionAsm>& funcs = emitter.functions();
    for (size_t f = 0; f < funcs.size(); ++f) {
        const ARM64FunctionAsm& fn = funcs[f];
        FunctionLayoutEntry entry;
        entry.name = "_" + fn.functionName;
        entry.stackFrameBytes = fn.allocation.frame.totalFrameSize;
        entry.spilledVars = fn.allocation.spilledCount;

        for (size_t i = 0; i < fn.instructions.size(); ++i) {
            const ARM64Insn& ins = fn.instructions[i];
            if (ins.kind != ARM64InsnKind::Instruction) continue;

            ++entry.totalInsns;
            InsnCategory cat = classifyMnemonic(ins.mnemonic);
            switch (cat) {
                case InsnCategory::ALU:    ++entry.aluInsns;    break;
                case InsnCategory::Memory: ++entry.memInsns;    break;
                case InsnCategory::Branch: ++entry.branchInsns; break;
                case InsnCategory::Call:
                    ++entry.callInsns;
                    if (!ins.op1.empty() && emitter.findFunction(
                            ins.op1[0] == '_' ? ins.op1.substr(1) : ins.op1) == nullptr) {
                        addUniqueSymbol(report.symbols,
                                        LayoutItem(ins.op1, "UNDEF", 1, 0, "external runtime symbol"));
                    }
                    break;
                case InsnCategory::Move:   ++entry.moveInsns;   break;
                case InsnCategory::Other:  ++entry.otherInsns;  break;
            }
        }

        entry.codeBytes = entry.totalInsns * 4; // AArch64 instructions are fixed 32-bit (4 bytes)
        report.functions.push_back(entry);

        report.totalInstructions += entry.totalInsns;
        report.totalALU          += entry.aluInsns;
        report.totalMemory       += entry.memInsns;
        report.totalBranch       += entry.branchInsns;
        report.totalCall         += entry.callInsns;
        report.totalMove         += entry.moveInsns;
        report.totalOther        += entry.otherInsns;

        std::string symDetail = (fn.functionName == "main")
                                    ? "Mach-O entry point (global)"
                                    : "defined function";
        addUniqueSymbol(report.symbols,
                        LayoutItem("_" + fn.functionName, "__TEXT,__text",
                                   entry.totalInsns, entry.codeBytes, symDetail));
    }

    // 2. Compute Mach-O section sizes
    report.estimatedTextBytes = report.totalInstructions * 4;
    report.estimatedConstBytes = static_cast<int>(emitter.floatPool().size()) * 8;

    int cstrBytes = 0;
    const NodeList<StringConstEntry>& strs = emitter.stringPool();
    for (size_t i = 0; i < strs.size(); ++i) {
        cstrBytes += measureUnescapedCStringBytes(strs[i].literal);
    }
    report.estimatedCStringBytes = cstrBytes;

    int dataBytes = 0;
    const NodeList<StaticDataEntry>& statics = emitter.staticData();
    for (size_t i = 0; i < statics.size(); ++i) {
        dataBytes += statics[i].byteSize;
        addUniqueSymbol(report.symbols,
                        LayoutItem(statics[i].label, "__DATA,__data",
                                   1, statics[i].byteSize, "static storage symbol"));
    }
    report.estimatedDataBytes = dataBytes;

    report.sections.push_back(LayoutItem(
        "__TEXT,__text", "code",
        report.totalInstructions, report.estimatedTextBytes,
        std::to_string(report.functions.size()) + " function(s), 4 bytes/insn"));
    report.sections.push_back(LayoutItem(
        "__TEXT,__const", "const",
        static_cast<int>(emitter.floatPool().size()), report.estimatedConstBytes,
        "IEEE-754 double constant pool"));
    report.sections.push_back(LayoutItem(
        "__TEXT,__cstring", "cstring",
        static_cast<int>(strs.size()), report.estimatedCStringBytes,
        "NUL-terminated string & printf/scanf formats"));
    report.sections.push_back(LayoutItem(
        "__DATA,__data", "data",
        static_cast<int>(statics.size()), report.estimatedDataBytes,
        "persistent static locals"));

    report.binaryFileBytes = queryFileSizeBytes(binaryPath);
    return report;
}

std::string BinaryItemizer::formatReport(const BinaryLayoutReport& report) {
    std::ostringstream out;
    out << "========================================================================\n";
    out << "  Citu Compiler (cituc) — Assembly & Mach-O Binary Layout Itemizer\n";
    out << "========================================================================\n";
    out << "Source File        : " << report.sourceFile << "\n";
    out << "Optimization Level : -O" << report.optLevel << "\n";
    out << "Target ABI         : Apple Silicon AArch64 (Mach-O)\n";
    if (!report.binaryPath.empty() && report.binaryFileBytes >= 0) {
        out << "Binary File        : " << report.binaryPath
            << " (" << report.binaryFileBytes << " bytes)\n";
    }
    out << "\n";

    // 1. Instruction Category Summary
    out << "[1] AArch64 Instruction Breakdown (Total: " << report.totalInstructions
        << " insns, " << report.estimatedTextBytes << " code bytes)\n";
    out << "------------------------------------------------------------------------\n";
    out << "  Category       | Count | Share\n";
    out << "  ---------------+-------+--------\n";
    auto pct = [&](int n) -> std::string {
        if (report.totalInstructions <= 0) return "0.0%";
        double p = (100.0 * static_cast<double>(n)) / static_cast<double>(report.totalInstructions);
        std::ostringstream s;
        s << std::fixed << std::setprecision(1) << p << "%";
        return s.str();
    };
    out << "  ALU / Compute  | " << std::setw(5) << report.totalALU    << " | " << pct(report.totalALU) << "\n";
    out << "  Memory (LD/ST) | " << std::setw(5) << report.totalMemory << " | " << pct(report.totalMemory) << "\n";
    out << "  Branches / Cmp | " << std::setw(5) << report.totalBranch << " | " << pct(report.totalBranch) << "\n";
    out << "  ABI Calls (BL) | " << std::setw(5) << report.totalCall   << " | " << pct(report.totalCall) << "\n";
    out << "  Moves (MOV)    | " << std::setw(5) << report.totalMove   << " | " << pct(report.totalMove) << "\n";
    if (report.totalOther > 0) {
        out << "  Other          | " << std::setw(5) << report.totalOther << " | " << pct(report.totalOther) << "\n";
    }
    out << "\n";

    // 2. Per-Function Breakdown
    out << "[2] Per-Function Layout\n";
    out << "------------------------------------------------------------------------\n";
    out << "  Function              | Insns | Code(B) | Frame(B) | Spills | ALU/Mem/Br/Call/Mov\n";
    out << "  ----------------------+-------+---------+----------+--------+---------------------\n";
    for (size_t i = 0; i < report.functions.size(); ++i) {
        const FunctionLayoutEntry& fn = report.functions[i];
        out << "  " << std::left << std::setw(21) << fn.name << " | "
            << std::right << std::setw(5) << fn.totalInsns << " | "
            << std::setw(7) << fn.codeBytes << " | "
            << std::setw(8) << fn.stackFrameBytes << " | "
            << std::setw(6) << fn.spilledVars << " | "
            << fn.aluInsns << "/" << fn.memInsns << "/" << fn.branchInsns
            << "/" << fn.callInsns << "/" << fn.moveInsns << "\n";
    }
    out << "\n";

    // 3. Mach-O Sections
    out << "[3] Mach-O Section Summary\n";
    out << "------------------------------------------------------------------------\n";
    out << "  Section            | Items | Est. Bytes | Notes\n";
    out << "  -------------------+-------+------------+-----------------------------\n";
    for (size_t i = 0; i < report.sections.size(); ++i) {
        const LayoutItem& sec = report.sections[i];
        out << "  " << std::left << std::setw(18) << sec.name << " | "
            << std::right << std::setw(5) << sec.count << " | "
            << std::setw(10) << sec.byteSize << " | "
            << sec.detail << "\n";
    }
    out << "\n";

    // 4. Symbol Table Summary
    out << "[4] Symbol Table Summary (" << report.symbols.size() << " symbols)\n";
    out << "------------------------------------------------------------------------\n";
    out << "  Symbol                                   | Section          | Detail\n";
    out << "  -----------------------------------------+------------------+-----------------\n";
    for (size_t i = 0; i < report.symbols.size(); ++i) {
        const LayoutItem& sym = report.symbols[i];
        out << "  " << std::left << std::setw(40) << sym.name << " | "
            << std::setw(16) << sym.category << " | " << sym.detail << "\n";
    }
    out << "========================================================================\n";
    return out.str();
}

bool BinaryItemizer::writeReportFile(const BinaryLayoutReport& report,
                                     const std::string& outputPath,
                                     ErrorList& errors) {
    std::ofstream out(outputPath);
    if (!out.is_open()) {
        errors.reportError(ErrorPhase::Semantic, outputPath, 1, 1,
                           "unable to write layout report '" + outputPath + "'");
        return false;
    }
    out << formatReport(report);
    return true;
}

} // namespace citu

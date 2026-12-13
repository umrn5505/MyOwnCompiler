#ifndef CITU_BINARY_ITEMIZER_HPP
#define CITU_BINARY_ITEMIZER_HPP

#include "../codegen/arm64_emitter.hpp"
#include "../common/error_reporter.hpp"
#include "../common/node_list.hpp"
#include <cstdint>
#include <string>

namespace citu {

// ============================================================================
// InsnCategory — Hardware Instruction Classification for Layout Reports
// ============================================================================
enum class InsnCategory {
    ALU,
    Memory,
    Branch,
    Call,
    Move,
    Other
};

// ============================================================================
// LayoutItem — Single Section or Symbol Row in BinaryLayoutReport
// ============================================================================
struct LayoutItem {
    std::string name;
    std::string category;
    int         count;
    int         byteSize;
    std::string detail;

    LayoutItem()
        : name(""), category(""), count(0), byteSize(0), detail("") {}

    LayoutItem(const std::string& n,
               const std::string& cat,
               int cnt,
               int bytes,
               const std::string& det)
        : name(n), category(cat), count(cnt), byteSize(bytes), detail(det) {}
};

// ============================================================================
// FunctionLayoutEntry — Per-Function Instruction & Stack Breakdown
// ============================================================================
struct FunctionLayoutEntry {
    std::string name;
    int         totalInsns;
    int         aluInsns;
    int         memInsns;
    int         branchInsns;
    int         callInsns;
    int         moveInsns;
    int         otherInsns;
    int         codeBytes;       // Fixed 4 bytes per AArch64 instruction
    int         stackFrameBytes; // 16-byte aligned Mach-O stack frame
    int         spilledVars;

    FunctionLayoutEntry()
        : name(""),
          totalInsns(0),
          aluInsns(0),
          memInsns(0),
          branchInsns(0),
          callInsns(0),
          moveInsns(0),
          otherInsns(0),
          codeBytes(0),
          stackFrameBytes(0),
          spilledVars(0) {}
};

// ============================================================================
// BinaryLayoutReport — Complete Assembly & Mach-O Binary Breakdown (--itemize)
// Built strictly on NodeList<T> (zero STL container wrappers).
// ============================================================================
struct BinaryLayoutReport {
    std::string                   sourceFile;
    std::string                   binaryPath;
    int                           optLevel;
    NodeList<FunctionLayoutEntry> functions;
    NodeList<LayoutItem>          sections;
    NodeList<LayoutItem>          symbols;

    int                           totalInstructions;
    int                           totalALU;
    int                           totalMemory;
    int                           totalBranch;
    int                           totalCall;
    int                           totalMove;
    int                           totalOther;
    int                           estimatedTextBytes;
    int                           estimatedConstBytes;
    int                           estimatedCStringBytes;
    int                           estimatedDataBytes;
    long long                     binaryFileBytes; // -1 if no binary on disk yet

    BinaryLayoutReport()
        : sourceFile(""),
          binaryPath(""),
          optLevel(2),
          functions(),
          sections(),
          symbols(),
          totalInstructions(0),
          totalALU(0),
          totalMemory(0),
          totalBranch(0),
          totalCall(0),
          totalMove(0),
          totalOther(0),
          estimatedTextBytes(0),
          estimatedConstBytes(0),
          estimatedCStringBytes(0),
          estimatedDataBytes(0),
          binaryFileBytes(-1) {}
};

// ============================================================================
// BinaryItemizer — Inspects ARM64Emitter Output & Mach-O Object/Executable Size
// Produces structured BinaryLayoutReport and <filename>.layout.txt reports.
// ============================================================================
class BinaryItemizer {
private:
    static int measureUnescapedCStringBytes(const std::string& quotedLiteral);
    static void addUniqueSymbol(NodeList<LayoutItem>& list, const LayoutItem& item);

public:
    static InsnCategory classifyMnemonic(const std::string& mnemonic);
    static long long queryFileSizeBytes(const std::string& path);

    static BinaryLayoutReport analyze(const ARM64Emitter& emitter,
                                      const std::string& sourceFile,
                                      int optLevel,
                                      const std::string& binaryPath = "");

    static std::string formatReport(const BinaryLayoutReport& report);

    static bool writeReportFile(const BinaryLayoutReport& report,
                                const std::string& outputPath,
                                ErrorList& errors);
};

} // namespace citu

#endif // CITU_BINARY_ITEMIZER_HPP

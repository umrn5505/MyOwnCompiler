#ifndef CITU_CLI_PARSER_HPP
#define CITU_CLI_PARSER_HPP

#include <iostream>
#include <string>

namespace citu {

// ============================================================================
// CompilerConfig — Structured Configuration Parsed from CLI Arguments
// Supports standard compiler flags (-o, -O0/-O1/-O2, -S, -c, --emit-all,
// --itemize, --stats, -v, -h, --version) and opt-in AI optimization (-ai).
// ============================================================================
struct CompilerConfig {
    std::string inputFile;
    std::string outputFile;      // Final binary/artifact path (-o <file>; default <stem>.out)
    std::string artifactStem;    // Prefix for intermediate files (.prep .. .layout.txt)
    std::string displayName;     // Basename of inputFile

    // Optimization level: 0 = none (-O0), 1 = IR only (-O1), 2 = IR + ARM64 peephole (-O2)
    int         optLevel;

    // Strict opt-in AI logic optimizer (ALWAYS false unless user passes -ai)
    bool        enableAI;
    std::string aiModelName;     // Default "qwen2.5-coder:1.5b", overridable via --ai-model

    // Pipeline stop / mode controls
    bool        prepOnly;        // --prep-only
    bool        stopAtAsm;       // -S (emit .s assembly only)
    bool        compileOnly;     // -c (assemble .o object file only)

    // Individual intermediate emission flags
    bool        explicitEmitFlag;
    bool        emitAll;         // --emit-all
    bool        emitPrep;
    bool        emitTokens;
    bool        emitParseTree;
    bool        emitAst;
    bool        emitSymtab;
    bool        emitIR;
    bool        emitOptIR;
    bool        emitAsm;
    bool        emitLinkMap;

    // Stdout inspection flags
    bool        printTokens;
    bool        printAst;
    bool        printSymtab;
    bool        printIR;
    bool        printOptIR;
    bool        printAsm;

    // Diagnostics & layout reporting
    bool        itemizeLayout;   // --itemize -> writes <stem>.layout.txt
    bool        showStats;       // --stats   -> prints timings, IR/ASM deltas & binary size
    bool        verbose;         // -v / --verbose
    bool        showHelp;        // -h / --help
    bool        showVersion;     // --version

    CompilerConfig()
        : inputFile(""),
          outputFile(""),
          artifactStem(""),
          displayName(""),
          optLevel(2),
          enableAI(false),
          aiModelName("qwen2.5-coder:1.5b"),
          prepOnly(false),
          stopAtAsm(false),
          compileOnly(false),
          explicitEmitFlag(false),
          emitAll(false),
          emitPrep(false),
          emitTokens(false),
          emitParseTree(false),
          emitAst(false),
          emitSymtab(false),
          emitIR(false),
          emitOptIR(false),
          emitAsm(false),
          emitLinkMap(false),
          printTokens(false),
          printAst(false),
          printSymtab(false),
          printIR(false),
          printOptIR(false),
          printAsm(false),
          itemizeLayout(false),
          showStats(false),
          verbose(false),
          showHelp(false),
          showVersion(false) {}
};

// ============================================================================
// CLIParseResult — Outcome of Parsing argv
// ============================================================================
struct CLIParseResult {
    bool           ok;
    std::string    errorMessage;
    CompilerConfig config;

    CLIParseResult() : ok(true), errorMessage(""), config() {}
};

// ============================================================================
// CLIParser — Clean Command-Line Driver Interface for `cituc`
// ============================================================================
class CLIParser {
public:
    static constexpr const char* kVersionString = "cituc 1.0.0 (Citu Compiler — Apple Silicon AArch64 / Mach-O)";

    static std::string getStemPath(const std::string& path);
    static std::string getFileName(const std::string& path);

    static CLIParseResult parse(int argc, const char* const* argv);
    static void printUsage(const char* progName, std::ostream& out = std::cout);
    static void printVersion(std::ostream& out = std::cout);
};

} // namespace citu

#endif // CITU_CLI_PARSER_HPP

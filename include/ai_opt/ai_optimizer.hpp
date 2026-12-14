#ifndef CITU_AI_OPTIMIZER_HPP
#define CITU_AI_OPTIMIZER_HPP

#include "../common/error_reporter.hpp"
#include "../common/node_list.hpp"
#include "../ir/cfg.hpp"
#include <string>

namespace citu {

// ============================================================================
// AIOptMetrics — Before/After Metrics & Status for Opt-In `-ai` Optimization
// ============================================================================
struct AIOptMetrics {
    std::string modelName;
    std::string backendUsed;          // "ollama-http", "mock-provider", "offline-fallback"
    bool        aiInvoked;
    bool        aiAccepted;
    bool        fellBackToDeterministic;
    std::string statusNote;
    std::string aiRationale;

    int         irBlocksBefore;
    int         irBlocksAfter;
    int         irInsnsBefore;
    int         irInsnsAfter;
    int         asmInsnsBefore;
    int         asmInsnsAfter;
    int         codeBytesBefore;
    int         codeBytesAfter;
    long long   binaryBytesBefore;
    long long   binaryBytesAfter;

    AIOptMetrics()
        : modelName("qwen2.5-coder:1.5b"),
          backendUsed("none"),
          aiInvoked(false),
          aiAccepted(false),
          fellBackToDeterministic(false),
          statusNote(""),
          aiRationale(""),
          irBlocksBefore(0),
          irBlocksAfter(0),
          irInsnsBefore(0),
          irInsnsAfter(0),
          asmInsnsBefore(0),
          asmInsnsAfter(0),
          codeBytesBefore(0),
          codeBytesAfter(0),
          binaryBytesBefore(-1),
          binaryBytesAfter(-1) {}
};

// ============================================================================
// AIOptimizer — Strict Opt-In Local Coding LLM Optimizer (`-ai`)
// Design Guarantees:
//   1. Disabled by default: NEVER runs unless `config.enableAI == true`.
//   2. Non-destructive: NEVER modifies `<filename>.citu`. Operates strictly
//      on the CFG/TAC IR layer and writes separate `.ai.ir`, `.ai.s`, and
//      `.ai.report.txt` artifacts.
//   3. Safety-gated: Parses and structurally validates any candidate CFG
//      returned by the local LLM before accepting it.
//   4. Graceful fallback: If Ollama (`127.0.0.1:11434`) is offline or returns
//      invalid TAC, logs a warning and falls back cleanly to `-O2` IR.
// ============================================================================
class AIOptimizer {
private:
    static std::string jsonEscape(const std::string& raw);
    static std::string buildOptimizationPrompt(const std::string& irText);
    static bool queryOllamaLocal(const std::string& modelName,
                                 const std::string& prompt,
                                 std::string& outResponse,
                                 std::string& outErr);
    static bool parseQuadrupleLine(const std::string& line, Quadruple& outQuad);
    static bool parseCandidateIR(const std::string& llmOutput,
                                 const IRProgram& baseline,
                                 IRProgram& outCandidate,
                                 std::string& outRationale,
                                 std::string& outReason);
    static bool validateCandidateSemantics(const IRProgram& baseline,
                                           const IRProgram& candidate,
                                           std::string& outReason);
    static void replaceProgramContents(IRProgram& dst, IRProgram& src);
    static void countProgramIR(const IRProgram& prog, int& outBlocks, int& outInsns);

public:
    // Decode a JSON string field (including \uXXXX escapes from Go's encoding/json)
    static bool extractJsonStringField(const std::string& json,
                                       const std::string& fieldName,
                                       std::string& outValue);

    // Run opt-in AI IR optimization in-place on `program`.
    // Optional `overrideResponse` allows deterministic unit/QA testing without a live LLM.
    static AIOptMetrics optimize(IRProgram& program,
                                 const std::string& modelName,
                                 ErrorList& errors,
                                 bool verbose = false,
                                 const std::string& overrideResponse = "");

    // Format before/after comparison report (<stem>.ai.report.txt)
    static std::string formatReport(const std::string& sourceFile,
                                    const std::string& aiIrPath,
                                    const std::string& aiAsmPath,
                                    const std::string& outputBinaryPath,
                                    const AIOptMetrics& metrics);

    // Write <stem>.ai.report.txt to disk
    static bool writeReportFile(const std::string& sourceFile,
                                const std::string& aiIrPath,
                                const std::string& aiAsmPath,
                                const std::string& outputBinaryPath,
                                const AIOptMetrics& metrics,
                                const std::string& reportPath,
                                ErrorList& errors);
};

} // namespace citu

#endif // CITU_AI_OPTIMIZER_HPP

#include "../include/cli/binary_itemizer.hpp"
#include "../include/cli/cli_parser.hpp"
#include "../include/codegen/arm64_emitter.hpp"
#include "../include/common/error_reporter.hpp"
#include "../include/common/token.hpp"
#include "../include/ir/cfg.hpp"
#include "../include/ir/ir_generator.hpp"
#include "../include/lexer/lexer.hpp"
#include "../include/lexer/preprocessor.hpp"
#include "../include/optimizer/ir_optimizer.hpp"
#include "../include/parser/ast.hpp"
#include "../include/parser/parse_tree.hpp"
#include "../include/parser/parser.hpp"
#include "../include/semantic/semantic_analyzer.hpp"
#include "../include/semantic/symbol_table.hpp"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <string>

namespace {

int countIRInstructions(const citu::IRProgram& program) {
    int total = 0;
    const citu::NodeList<citu::CFG*>& funcs = program.functions();
    for (size_t f = 0; f < funcs.size(); ++f) {
        const citu::NodeList<citu::BasicBlock*>& blocks = funcs[f]->blocks();
        for (size_t b = 0; b < blocks.size(); ++b) {
            total += static_cast<int>(blocks[b]->instructions().size());
        }
    }
    return total;
}

double elapsedMs(const std::chrono::steady_clock::time_point& t0,
                 const std::chrono::steady_clock::time_point& t1) {
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

} // namespace

int main(int argc, char* argv[]) {
    citu::CLIParseResult parsedCLI = citu::CLIParser::parse(argc, argv);
    if (!parsedCLI.ok) {
        std::cerr << "cituc: error: " << parsedCLI.errorMessage << "\n";
        citu::CLIParser::printUsage(argv[0], std::cerr);
        return 1;
    }

    const citu::CompilerConfig& cfg = parsedCLI.config;
    if (cfg.showHelp) {
        citu::CLIParser::printUsage(argv[0], std::cout);
        return 0;
    }
    if (cfg.showVersion) {
        citu::CLIParser::printVersion(std::cout);
        return 0;
    }

    const std::string& stem = cfg.artifactStem;
    const std::string prepPath      = stem + ".prep";
    const std::string tokensPath    = stem + ".tokens";
    const std::string parseTreePath = stem + ".parsetree";
    const std::string astPath       = stem + ".ast";
    const std::string symtabPath    = stem + ".symtab";
    const std::string irPath        = stem + ".ir";
    const std::string optIrPath     = stem + ".opt.ir";
    const std::string asmPath       = cfg.stopAtAsm ? cfg.outputFile : (stem + ".s");
    const std::string layoutPath    = stem + ".layout.txt";

    citu::ErrorList errors;

    auto tTotalStart = std::chrono::steady_clock::now();
    double msPrep = 0.0, msLex = 0.0, msParse = 0.0, msSema = 0.0;
    double msIR = 0.0, msOpt = 0.0, msAsm = 0.0;
    int irCountBefore = 0;
    int irCountAfter = 0;
    int asmInsnCount = 0;
    int peepholeRemoved = 0;
    int textCodeBytes = 0;

    if (cfg.verbose) {
        std::cout << "[cituc] input='" << cfg.inputFile
                  << "' opt=-O" << cfg.optLevel
                  << " ai=" << (cfg.enableAI ? ("on (" + cfg.aiModelName + ")") : "off")
                  << " output='" << cfg.outputFile << "'\n";
    }

    // Stage 1: Preprocessor
    auto t0 = std::chrono::steady_clock::now();
    citu::Preprocessor preprocessor(errors);
    std::string prepContent = preprocessor.processFile(cfg.inputFile, cfg.displayName);
    if (cfg.emitPrep && (!prepContent.empty() || !errors.hasErrors())) {
        citu::Preprocessor::writePrepFile(prepContent, prepPath, errors);
    }
    msPrep = elapsedMs(t0, std::chrono::steady_clock::now());

    if (cfg.prepOnly) {
        if (errors.hasErrors()) {
            errors.printAll(std::cerr);
            return 1;
        }
        std::cout << "[cituc] Preprocessed '" << cfg.inputFile << "' -> '" << prepPath << "'\n";
        return 0;
    }

    // Stage 2: Lexical Analyzer
    t0 = std::chrono::steady_clock::now();
    citu::Lexer lexer(prepContent, cfg.displayName, errors);
    citu::TokenStream stream = lexer.tokenize();
    if (cfg.emitTokens) {
        citu::Lexer::writeTokensFile(stream, cfg.displayName, tokensPath, errors);
    }
    if (cfg.printTokens) {
        std::cout << citu::Lexer::formatTokensTable(stream, cfg.displayName, errors);
    }
    msLex = elapsedMs(t0, std::chrono::steady_clock::now());

    // Stages 3-7: Parser -> Semantic -> IR -> Optimizer -> ARM64 CodeGen -> Itemizer
    bool needAsm = (cfg.emitAsm || cfg.printAsm || cfg.stopAtAsm ||
                    cfg.compileOnly || cfg.itemizeLayout || cfg.showStats);
    bool needOpt = ((cfg.optLevel >= 1) && (cfg.emitOptIR || cfg.printOptIR || needAsm)) ||
                   cfg.emitOptIR || cfg.printOptIR;
    bool needIR  = (cfg.emitIR || cfg.printIR || needOpt || needAsm);
    bool needParser = (cfg.emitParseTree || cfg.emitAst || cfg.printAst ||
                       cfg.emitSymtab || cfg.printSymtab || needIR);

    if (needParser) {
        if (cfg.verbose) std::cout << "[cituc] Stage 3: Parsing...\n";
        t0 = std::chrono::steady_clock::now();
        citu::Parser parser(stream, errors, cfg.displayName);
        citu::ParseResult result = parser.parse();
        msParse = elapsedMs(t0, std::chrono::steady_clock::now());

        if (cfg.emitParseTree && result.parseTree != nullptr) {
            citu::ParseTreeNode::writeToFile(result.parseTree, cfg.displayName, parseTreePath, errors);
        }

        bool needSemantic = (cfg.emitSymtab || cfg.printSymtab || needIR);
        if (needSemantic && !errors.hasErrors() && result.ast != nullptr) {
            if (cfg.verbose) std::cout << "[cituc] Stage 4: Semantic Analysis...\n";
            t0 = std::chrono::steady_clock::now();
            citu::SemanticAnalyzer semantic(errors, cfg.displayName);
            semantic.analyze(result.ast);
            msSema = elapsedMs(t0, std::chrono::steady_clock::now());

            if (cfg.emitSymtab) {
                semantic.symbolTable().writeSymtabFile(cfg.displayName, symtabPath, errors);
            }
            if (cfg.printSymtab) {
                std::cout << semantic.symbolTable().formatSymtab(cfg.displayName, errors);
            }

            if (needIR && !errors.hasErrors()) {
                if (cfg.verbose) std::cout << "[cituc] Stage 5: Direct CFG IR Generation...\n";
                t0 = std::chrono::steady_clock::now();
                citu::IRGenerator irGen(&semantic.symbolTable(), errors);
                irGen.generate(result.ast);
                msIR = elapsedMs(t0, std::chrono::steady_clock::now());
                irCountBefore = countIRInstructions(irGen.program());
                irCountAfter = irCountBefore;

                if (cfg.emitIR) {
                    irGen.program().writeIRFile(cfg.displayName, irPath, errors);
                }
                if (cfg.printIR) {
                    std::cout << irGen.program().formatIR(cfg.displayName);
                }

                // Stage 6: Machine-Independent IR Optimization (-O1 / -O2)
                if (cfg.optLevel >= 1 && needOpt && !errors.hasErrors()) {
                    if (cfg.verbose) {
                        std::cout << "[cituc] Stage 6: Machine-Independent IR Optimization (-O"
                                  << cfg.optLevel << ")...\n";
                    }
                    t0 = std::chrono::steady_clock::now();
                    citu::IROptimizer optimizer;
                    optimizer.optimize(irGen.program());
                    msOpt = elapsedMs(t0, std::chrono::steady_clock::now());
                    irCountAfter = countIRInstructions(irGen.program());
                    const std::string optSummary = optimizer.stats().summary();

                    if (cfg.emitOptIR) {
                        irGen.program().writeOptIRFile(cfg.displayName, optIrPath, optSummary, errors);
                    }
                    if (cfg.printOptIR) {
                        std::cout << irGen.program().formatOptIR(cfg.displayName, optSummary);
                    }
                } else if ((cfg.emitOptIR || cfg.printOptIR) && !errors.hasErrors()) {
                    // -O0 with explicit --emit-opt-ir writes unoptimized IR clearly marked -O0
                    const std::string summary = "disabled (-O0)";
                    if (cfg.emitOptIR) {
                        irGen.program().writeOptIRFile(cfg.displayName, optIrPath, summary, errors);
                    }
                    if (cfg.printOptIR) {
                        std::cout << irGen.program().formatOptIR(cfg.displayName, summary);
                    }
                }

                // Opt-in -ai hook (wired to local LLM in Sub-Phase 8.3)
                if (cfg.enableAI && cfg.verbose) {
                    std::cout << "[cituc] Opt-in AI mode (-ai, model='" << cfg.aiModelName
                              << "') enabled; original source '" << cfg.inputFile
                              << "' is read-only.\n";
                }

                // Stage 7: Apple Silicon ARM64 Target Code Generation
                if (needAsm && !errors.hasErrors()) {
                    bool runPeephole = (cfg.optLevel >= 2);
                    if (cfg.verbose) {
                        std::cout << "[cituc] Stage 7: ARM64 CodeGen (peephole="
                                  << (runPeephole ? "on" : "off") << ")...\n";
                    }
                    t0 = std::chrono::steady_clock::now();
                    citu::ARM64Emitter emitter;
                    emitter.emitProgram(irGen.program(), &semantic.symbolTable(), runPeephole);
                    msAsm = elapsedMs(t0, std::chrono::steady_clock::now());

                    peepholeRemoved = emitter.peepholeStats().totalChanges();

                    if (cfg.emitAsm || cfg.stopAtAsm) {
                        emitter.writeAssemblyFile(cfg.displayName, asmPath, errors);
                    }
                    if (cfg.printAsm) {
                        std::cout << emitter.formatAssembly(cfg.displayName);
                    }

                    // Binary / Assembly Layout Itemizer (--itemize or --stats)
                    if (cfg.itemizeLayout || cfg.showStats) {
                        citu::BinaryLayoutReport report =
                            citu::BinaryItemizer::analyze(emitter, cfg.displayName, cfg.optLevel);
                        asmInsnCount = report.totalInstructions;
                        textCodeBytes = report.estimatedTextBytes;

                        if (cfg.itemizeLayout) {
                            citu::BinaryItemizer::writeReportFile(report, layoutPath, errors);
                        }
                    }
                }
            }
        }

        if (cfg.emitAst && result.ast != nullptr) {
            citu::ProgramNode::writeToFile(result.ast, cfg.displayName, astPath, errors);
        }
        if (cfg.printAst && result.ast != nullptr) {
            std::cout << result.ast->format(cfg.displayName);
        }
    }

    if (errors.size() > 0) {
        errors.printAll(std::cerr);
    }

    if (errors.hasErrors()) {
        std::cerr << "[cituc] Compilation stopped with " << errors.errorCount()
                  << " error(s) and " << errors.warningCount() << " warning(s).\n";
        return 1;
    }

    double totalMs = elapsedMs(tTotalStart, std::chrono::steady_clock::now());

    if (cfg.showStats) {
        std::cout << "\n--- cituc Compilation Stats (-O" << cfg.optLevel
                  << (cfg.enableAI ? " + -ai" : "") << ") ---\n"
                  << std::fixed << std::setprecision(2)
                  << "  Timings (ms) : prep=" << msPrep
                  << " lex=" << msLex
                  << " parse=" << msParse
                  << " sema=" << msSema
                  << " ir=" << msIR
                  << " opt=" << msOpt
                  << " asm=" << msAsm
                  << " | total=" << totalMs << " ms\n"
                  << "  IR Quadruples: " << irCountBefore << " -> " << irCountAfter
                  << " (delta " << (irCountAfter - irCountBefore) << ")\n"
                  << "  ARM64 Output : " << asmInsnCount << " instructions ("
                  << textCodeBytes << " code bytes, " << peepholeRemoved
                  << " peephole cleanups)\n";
        long long asmBytes = citu::BinaryItemizer::queryFileSizeBytes(asmPath);
        if (asmBytes >= 0) {
            std::cout << "  Assembly File: " << asmPath << " (" << asmBytes << " bytes)\n";
        }
    }

    std::cout << "[cituc] Success (-O" << cfg.optLevel << "): '" << cfg.inputFile << "' -> "
              << (cfg.emitPrep ? "'" + prepPath + "' " : "")
              << (cfg.emitTokens ? "'" + tokensPath + "' " : "")
              << (cfg.emitParseTree ? "'" + parseTreePath + "' " : "")
              << (cfg.emitAst ? "'" + astPath + "' " : "")
              << (cfg.emitSymtab ? "'" + symtabPath + "' " : "")
              << (cfg.emitIR ? "'" + irPath + "' " : "")
              << (cfg.emitOptIR ? "'" + optIrPath + "' " : "")
              << ((cfg.emitAsm || cfg.stopAtAsm) ? "'" + asmPath + "' " : "")
              << (cfg.itemizeLayout ? "'" + layoutPath + "' " : "")
              << "(" << stream.size() << " tokens, 0 errors, "
              << errors.warningCount() << " warnings)\n";
    return 0;
}

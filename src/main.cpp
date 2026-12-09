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

#include <iostream>
#include <string>

namespace {

std::string getStemPath(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    size_t dot = path.find_last_of('.');
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) {
        return path.substr(0, dot);
    }
    return path;
}

std::string getFileName(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    if (slash == std::string::npos) {
        return path;
    }
    return path.substr(slash + 1);
}

void printUsage(const char* progName) {
    std::cout << "Citu Compiler — Phase 7 (Preprocessor, Lexer, Parser, Semantic, IR, Optimizer & ARM64 CodeGen)\n"
              << "Usage:\n"
              << "  " << progName << " <source.citu> [options]\n\n"
              << "Options:\n"
              << "  --emit-all         Emit .prep, .tokens, .parsetree, .ast, .symtab, .ir, .opt.ir, and .s (default)\n"
              << "  --emit-prep        Emit <stem>.prep\n"
              << "  --emit-tokens      Emit <stem>.tokens\n"
              << "  --emit-parsetree   Emit <stem>.parsetree\n"
              << "  --emit-ast         Emit <stem>.ast\n"
              << "  --emit-symtab      Emit <stem>.symtab (runs Semantic Analyzer)\n"
              << "  --emit-ir          Emit <stem>.ir (runs Direct CFG IR Generator)\n"
              << "  --emit-opt-ir      Emit <stem>.opt.ir (runs Machine-Independent IR Optimizer)\n"
              << "  --emit-asm         Emit <stem>.s (runs Apple Silicon ARM64 Code Generator)\n"
              << "  --prep-only        Run Preprocessor only and emit <stem>.prep\n"
              << "  --print-tokens     Print the formatted token table to stdout\n"
              << "  --print-ast        Print the formatted AST to stdout\n"
              << "  --print-symtab     Print the formatted scoped symbol table to stdout\n"
              << "  --print-ir         Print the generated CFG + TAC IR to stdout\n"
              << "  --print-opt-ir     Print the optimized CFG + TAC IR to stdout\n"
              << "  --print-asm        Print the generated Apple Silicon AArch64 assembly to stdout\n"
              << "  -o <prefix>        Custom output stem/path prefix\n"
              << "  --help, -h         Display this help message\n";
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }

    std::string inputPath;
    std::string outputStem;
    bool explicitEmitFlag = false;
    bool emitPrep = false;
    bool emitTokens = false;
    bool emitParseTree = false;
    bool emitAst = false;
    bool emitSymtab = false;
    bool emitIR = false;
    bool emitOptIR = false;
    bool emitAsm = false;
    bool prepOnly = false;
    bool printTokens = false;
    bool printAst = false;
    bool printSymtab = false;
    bool printIR = false;
    bool printOptIR = false;
    bool printAsm = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "--emit-all") {
            explicitEmitFlag = true;
            emitPrep = emitTokens = emitParseTree = emitAst = emitSymtab = emitIR = emitOptIR = emitAsm = true;
        } else if (arg == "--emit-prep") {
            explicitEmitFlag = true;
            emitPrep = true;
        } else if (arg == "--emit-tokens") {
            explicitEmitFlag = true;
            emitTokens = true;
        } else if (arg == "--emit-parsetree") {
            explicitEmitFlag = true;
            emitParseTree = true;
        } else if (arg == "--emit-ast") {
            explicitEmitFlag = true;
            emitAst = true;
        } else if (arg == "--emit-symtab") {
            explicitEmitFlag = true;
            emitSymtab = true;
        } else if (arg == "--emit-ir") {
            explicitEmitFlag = true;
            emitIR = true;
        } else if (arg == "--emit-opt-ir") {
            explicitEmitFlag = true;
            emitOptIR = true;
        } else if (arg == "--emit-asm") {
            explicitEmitFlag = true;
            emitAsm = true;
        } else if (arg == "--prep-only") {
            prepOnly = true;
            explicitEmitFlag = true;
            emitPrep = true;
        } else if (arg == "--print-tokens") {
            printTokens = true;
        } else if (arg == "--print-ast") {
            printAst = true;
        } else if (arg == "--print-symtab") {
            printSymtab = true;
        } else if (arg == "--print-ir") {
            printIR = true;
        } else if (arg == "--print-opt-ir") {
            printOptIR = true;
        } else if (arg == "--print-asm") {
            printAsm = true;
        } else if (arg == "-o" && i + 1 < argc) {
            outputStem = getStemPath(argv[++i]);
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "citu: unknown option '" << arg << "'\n";
            printUsage(argv[0]);
            return 1;
        } else {
            inputPath = arg;
        }
    }

    if (inputPath.empty()) {
        std::cerr << "citu: error: no input .citu file specified\n";
        return 1;
    }

    if (!explicitEmitFlag) {
        emitPrep = emitTokens = emitParseTree = emitAst = emitSymtab = emitIR = emitOptIR = emitAsm = true;
    }

    if (outputStem.empty()) {
        outputStem = getStemPath(inputPath);
    }

    std::string prepPath = outputStem + ".prep";
    std::string tokensPath = outputStem + ".tokens";
    std::string parseTreePath = outputStem + ".parsetree";
    std::string astPath = outputStem + ".ast";
    std::string symtabPath = outputStem + ".symtab";
    std::string irPath = outputStem + ".ir";
    std::string optIrPath = outputStem + ".opt.ir";
    std::string asmPath = outputStem + ".s";
    std::string displayName = getFileName(inputPath);

    citu::ErrorList errors;

    // Stage 1: Preprocessor
    citu::Preprocessor preprocessor(errors);
    std::string prepContent = preprocessor.processFile(inputPath, displayName);
    if (emitPrep && (!prepContent.empty() || !errors.hasErrors())) {
        citu::Preprocessor::writePrepFile(prepContent, prepPath, errors);
    }

    if (prepOnly) {
        if (errors.hasErrors()) {
            errors.printAll(std::cerr);
            return 1;
        }
        std::cout << "[Phase 5] Preprocessed '" << inputPath << "' -> '" << prepPath << "'\n";
        return 0;
    }

    // Stage 2: Lexical Analyzer
    citu::Lexer lexer(prepContent, displayName, errors);
    citu::TokenStream stream = lexer.tokenize();
    if (emitTokens) {
        citu::Lexer::writeTokensFile(stream, displayName, tokensPath, errors);
    }
    if (printTokens) {
        std::cout << citu::Lexer::formatTokensTable(stream, displayName, errors);
    }

    // Stages 3, 4, 5, 6 & 7: Parser -> Semantic -> IR -> Optimizer -> ARM64 CodeGen
    bool needAsm = (emitAsm || printAsm);
    bool needOpt = (emitOptIR || printOptIR || needAsm);
    bool needIR = (emitIR || printIR || needOpt);
    bool needParser = (emitParseTree || emitAst || printAst ||
                       emitSymtab || printSymtab || needIR);
    if (needParser) {
        citu::Parser parser(stream, errors, displayName);
        citu::ParseResult result = parser.parse();

        if (emitParseTree && result.parseTree != nullptr) {
            citu::ParseTreeNode::writeToFile(result.parseTree, displayName, parseTreePath, errors);
        }

        bool needSemantic = (emitSymtab || printSymtab || needIR);
        if (needSemantic && !errors.hasErrors() && result.ast != nullptr) {
            citu::SemanticAnalyzer semantic(errors, displayName);
            semantic.analyze(result.ast);

            if (emitSymtab) {
                semantic.symbolTable().writeSymtabFile(displayName, symtabPath, errors);
            }
            if (printSymtab) {
                std::cout << semantic.symbolTable().formatSymtab(displayName, errors);
            }

            // Stage 5: Direct CFG & Three-Address Code IR Generation
            if (needIR && !errors.hasErrors()) {
                citu::IRGenerator irGen(&semantic.symbolTable(), errors);
                irGen.generate(result.ast);

                if (emitIR) {
                    irGen.program().writeIRFile(displayName, irPath, errors);
                }
                if (printIR) {
                    std::cout << irGen.program().formatIR(displayName);
                }

                // Stage 6: Machine-Independent IR Optimization
                if (needOpt && !errors.hasErrors()) {
                    citu::IROptimizer optimizer;
                    optimizer.optimize(irGen.program());
                    const std::string optSummary = optimizer.stats().summary();

                    if (emitOptIR) {
                        irGen.program().writeOptIRFile(displayName, optIrPath, optSummary, errors);
                    }
                    if (printOptIR) {
                        std::cout << irGen.program().formatOptIR(displayName, optSummary);
                    }

                    // Stage 7: Apple Silicon ARM64 Target Code Generation & Peephole Optimizer
                    if (needAsm && !errors.hasErrors()) {
                        citu::ARM64Emitter emitter;
                        emitter.emitProgram(irGen.program(), &semantic.symbolTable(), true);

                        if (emitAsm) {
                            emitter.writeAssemblyFile(displayName, asmPath, errors);
                        }
                        if (printAsm) {
                            std::cout << emitter.formatAssembly(displayName);
                        }
                    }
                }
            }
        }

        if (emitAst && result.ast != nullptr) {
            citu::ProgramNode::writeToFile(result.ast, displayName, astPath, errors);
        }
        if (printAst && result.ast != nullptr) {
            std::cout << result.ast->format(displayName);
        }
    }

    if (errors.size() > 0) {
        errors.printAll(std::cerr);
    }

    if (errors.hasErrors()) {
        std::cerr << "[Phase 7] Compilation stopped with " << errors.errorCount()
                  << " error(s) and " << errors.warningCount() << " warning(s).\n";
        return 1;
    }

    std::cout << "[Phase 7] Success: '" << inputPath << "' -> "
              << (emitPrep ? "'" + prepPath + "' " : "")
              << (emitTokens ? "'" + tokensPath + "' " : "")
              << (emitParseTree ? "'" + parseTreePath + "' " : "")
              << (emitAst ? "'" + astPath + "' " : "")
              << (emitSymtab ? "'" + symtabPath + "' " : "")
              << (emitIR ? "'" + irPath + "' " : "")
              << (emitOptIR ? "'" + optIrPath + "' " : "")
              << (emitAsm ? "'" + asmPath + "' " : "")
              << "(" << stream.size() << " tokens, 0 errors, "
              << errors.warningCount() << " warnings)\n";
    return 0;
}

#include "../include/common/error_reporter.hpp"
#include "../include/common/token.hpp"
#include "../include/lexer/lexer.hpp"
#include "../include/lexer/preprocessor.hpp"
#include "../include/parser/ast.hpp"
#include "../include/parser/parse_tree.hpp"
#include "../include/parser/parser.hpp"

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
    std::cout << "Citu Compiler — Phase 3 (Preprocessor, Lexer & Syntax Analyzer)\n"
              << "Usage:\n"
              << "  " << progName << " <source.citu> [options]\n\n"
              << "Options:\n"
              << "  --emit-all         Emit .prep, .tokens, .parsetree, and .ast (default)\n"
              << "  --emit-prep        Emit <stem>.prep\n"
              << "  --emit-tokens      Emit <stem>.tokens\n"
              << "  --emit-parsetree   Emit <stem>.parsetree\n"
              << "  --emit-ast         Emit <stem>.ast\n"
              << "  --prep-only        Run Preprocessor only and emit <stem>.prep\n"
              << "  --print-tokens     Print the formatted token table to stdout\n"
              << "  --print-ast        Print the formatted AST to stdout\n"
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
    bool prepOnly = false;
    bool printTokens = false;
    bool printAst = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "--emit-all") {
            explicitEmitFlag = true;
            emitPrep = emitTokens = emitParseTree = emitAst = true;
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
        } else if (arg == "--prep-only") {
            prepOnly = true;
            explicitEmitFlag = true;
            emitPrep = true;
        } else if (arg == "--print-tokens") {
            printTokens = true;
        } else if (arg == "--print-ast") {
            printAst = true;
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
        emitPrep = emitTokens = emitParseTree = emitAst = true;
    }

    if (outputStem.empty()) {
        outputStem = getStemPath(inputPath);
    }

    std::string prepPath = outputStem + ".prep";
    std::string tokensPath = outputStem + ".tokens";
    std::string parseTreePath = outputStem + ".parsetree";
    std::string astPath = outputStem + ".ast";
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
        std::cout << "[Phase 3] Preprocessed '" << inputPath << "' -> '" << prepPath << "'\n";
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

    // Stage 3: Syntax Analyzer (Parser -> ParseTree + AST)
    if (emitParseTree || emitAst || printAst) {
        citu::Parser parser(stream, errors, displayName);
        citu::ParseResult result = parser.parse();

        if (emitParseTree && result.parseTree != nullptr) {
            citu::ParseTreeNode::writeToFile(result.parseTree, displayName, parseTreePath, errors);
        }
        if (emitAst && result.ast != nullptr) {
            citu::ProgramNode::writeToFile(result.ast, displayName, astPath, errors);
        }
        if (printAst && result.ast != nullptr) {
            std::cout << result.ast->format(displayName);
        }
    }

    if (errors.hasErrors()) {
        errors.printAll(std::cerr);
        std::cerr << "[Phase 3] Compilation stopped with " << errors.errorCount() << " error(s).\n";
        return 1;
    }

    std::cout << "[Phase 3] Success: '" << inputPath << "' -> "
              << (emitPrep ? "'" + prepPath + "' " : "")
              << (emitTokens ? "'" + tokensPath + "' " : "")
              << (emitParseTree ? "'" + parseTreePath + "' " : "")
              << (emitAst ? "'" + astPath + "' " : "")
              << "(" << stream.size() << " tokens, 0 errors)\n";
    return 0;
}

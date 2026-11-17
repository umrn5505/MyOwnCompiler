#include "../include/error_reporter.hpp"
#include "../include/lexer.hpp"
#include "../include/preprocessor.hpp"
#include "../include/token.hpp"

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
    std::cout << "Citu Compiler — Phase 2 (Preprocessor & Lexical Analyzer)\n"
              << "Usage:\n"
              << "  " << progName << " <source.citu> [options]\n\n"
              << "Options:\n"
              << "  --emit-all       Emit <stem>.prep and <stem>.tokens (default in Phase 2)\n"
              << "  --prep-only      Run Preprocessor only and emit <stem>.prep\n"
              << "  --print-tokens   Print the formatted token table to stdout\n"
              << "  -o <prefix>      Custom output stem/path prefix for .prep and .tokens\n"
              << "  --help, -h       Display this help message\n";
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }

    std::string inputPath;
    std::string outputStem;
    bool prepOnly = false;
    bool printTokens = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "--emit-all") {
            // Default behavior in Phase 2
        } else if (arg == "--prep-only") {
            prepOnly = true;
        } else if (arg == "--print-tokens") {
            printTokens = true;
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

    if (outputStem.empty()) {
        outputStem = getStemPath(inputPath);
    }

    std::string prepPath = outputStem + ".prep";
    std::string tokensPath = outputStem + ".tokens";
    std::string displayName = getFileName(inputPath);

    citu::ErrorList errors;

    // Stage 1: Preprocessor
    citu::Preprocessor preprocessor(errors);
    std::string prepContent = preprocessor.processFile(inputPath, displayName);
    if (!prepContent.empty() || !errors.hasErrors()) {
        citu::Preprocessor::writePrepFile(prepContent, prepPath, errors);
    }

    if (prepOnly) {
        if (errors.hasErrors()) {
            errors.printAll(std::cerr);
            return 1;
        }
        std::cout << "[Phase 2] Preprocessed '" << inputPath << "' -> '" << prepPath << "'\n";
        return 0;
    }

    // Stage 2: Lexical Analyzer
    citu::Lexer lexer(prepContent, displayName, errors);
    citu::TokenStream stream = lexer.tokenize();
    citu::Lexer::writeTokensFile(stream, displayName, tokensPath, errors);

    if (printTokens) {
        std::cout << citu::Lexer::formatTokensTable(stream, displayName, errors);
    }

    if (errors.hasErrors()) {
        errors.printAll(std::cerr);
        std::cerr << "[Phase 2] Failed with " << errors.errorCount() << " error(s). "
                  << "Intermediate files written to '" << prepPath << "' and '"
                  << tokensPath << "'.\n";
        return 1;
    }

    std::cout << "[Phase 2] Success: '" << inputPath << "' -> '" << prepPath
              << "' & '" << tokensPath << "' (" << stream.size()
              << " tokens, 0 errors)\n";
    return 0;
}

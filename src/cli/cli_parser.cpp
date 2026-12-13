#include "../../include/cli/cli_parser.hpp"

namespace citu {

std::string CLIParser::getStemPath(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    size_t dot = path.find_last_of('.');
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) {
        return path.substr(0, dot);
    }
    return path;
}

std::string CLIParser::getFileName(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    if (slash == std::string::npos) {
        return path;
    }
    return path.substr(slash + 1);
}

void CLIParser::printVersion(std::ostream& out) {
    out << kVersionString << "\n";
}

void CLIParser::printUsage(const char* progName, std::ostream& out) {
    out << kVersionString << "\n"
        << "Usage:\n"
        << "  " << progName << " <source.citu> [options]\n\n"
        << "Output & Pipeline Options:\n"
        << "  -o <file>          Set output path (e.g. -o app.exe; default <stem>.out)\n"
        << "  -S                 Stop after generating Apple Silicon ARM64 assembly (.s)\n"
        << "  -c                 Stop after assembling Mach-O relocatable object (.o)\n"
        << "  --emit-all         Emit all artifacts (.prep, .tokens, .parsetree, .ast,\n"
        << "                     .symtab, .ir, .opt.ir, .s, .linkmap)\n"
        << "  --emit-prep        Emit <stem>.prep\n"
        << "  --emit-tokens      Emit <stem>.tokens\n"
        << "  --emit-parsetree   Emit <stem>.parsetree\n"
        << "  --emit-ast         Emit <stem>.ast\n"
        << "  --emit-symtab      Emit <stem>.symtab\n"
        << "  --emit-ir          Emit <stem>.ir\n"
        << "  --emit-opt-ir      Emit <stem>.opt.ir\n"
        << "  --emit-asm         Emit <stem>.s\n"
        << "  --prep-only        Run Preprocessor only and emit <stem>.prep\n\n"
        << "Optimization Options:\n"
        << "  -O0                No optimization (raw IR and raw ARM64 assembly)\n"
        << "  -O1                Software IR optimization only (CFG folding/DCE/LICM)\n"
        << "  -O2                Software IR + ARM64 hardware peephole optimization (default)\n"
        << "  -ai                Opt-in on-demand local AI logic optimizer (non-destructive)\n"
        << "  --ai-model <name>  Override local AI model (default: qwen2.5-coder:1.5b)\n\n"
        << "Inspection & Diagnostics:\n"
        << "  --itemize          Emit <stem>.layout.txt itemizing assembly & binary sections\n"
        << "  --stats            Print phase timings, instruction deltas, and binary size\n"
        << "  --print-tokens     Print formatted token table to stdout\n"
        << "  --print-ast        Print formatted AST to stdout\n"
        << "  --print-symtab     Print formatted symbol table to stdout\n"
        << "  --print-ir         Print CFG + TAC IR to stdout\n"
        << "  --print-opt-ir     Print optimized CFG + TAC IR to stdout\n"
        << "  --print-asm        Print generated ARM64 assembly to stdout\n"
        << "  -v, --verbose      Print step-by-step pipeline trace\n"
        << "  -h, --help         Display this help message\n"
        << "  --version          Display compiler version information\n";
}

CLIParseResult CLIParser::parse(int argc, const char* const* argv) {
    CLIParseResult res;
    CompilerConfig& cfg = res.config;

    if (argc < 2) {
        res.ok = false;
        res.errorMessage = "no input .citu file specified";
        return res;
    }

    bool explicitOutputFile = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if (arg == "-h" || arg == "--help") {
            cfg.showHelp = true;
            return res;
        } else if (arg == "--version") {
            cfg.showVersion = true;
            return res;
        } else if (arg == "-v" || arg == "--verbose") {
            cfg.verbose = true;
        } else if (arg == "-O0") {
            cfg.optLevel = 0;
        } else if (arg == "-O1") {
            cfg.optLevel = 1;
        } else if (arg == "-O2") {
            cfg.optLevel = 2;
        } else if (arg == "-ai") {
            cfg.enableAI = true;
        } else if (arg == "--ai-model") {
            if (i + 1 >= argc) {
                res.ok = false;
                res.errorMessage = "option '--ai-model' requires a model name";
                return res;
            }
            cfg.aiModelName = argv[++i];
        } else if (arg == "-S") {
            cfg.stopAtAsm = true;
            cfg.explicitEmitFlag = true;
            cfg.emitAsm = true;
        } else if (arg == "-c") {
            cfg.compileOnly = true;
        } else if (arg == "-o") {
            if (i + 1 >= argc) {
                res.ok = false;
                res.errorMessage = "option '-o' requires an output file path";
                return res;
            }
            cfg.outputFile = argv[++i];
            explicitOutputFile = true;
        } else if (arg == "--emit-all") {
            cfg.explicitEmitFlag = true;
            cfg.emitAll = true;
            cfg.emitPrep = cfg.emitTokens = cfg.emitParseTree = cfg.emitAst = true;
            cfg.emitSymtab = cfg.emitIR = cfg.emitOptIR = cfg.emitAsm = true;
            cfg.emitLinkMap = true;
        } else if (arg == "--emit-prep") {
            cfg.explicitEmitFlag = true;
            cfg.emitPrep = true;
        } else if (arg == "--emit-tokens") {
            cfg.explicitEmitFlag = true;
            cfg.emitTokens = true;
        } else if (arg == "--emit-parsetree") {
            cfg.explicitEmitFlag = true;
            cfg.emitParseTree = true;
        } else if (arg == "--emit-ast") {
            cfg.explicitEmitFlag = true;
            cfg.emitAst = true;
        } else if (arg == "--emit-symtab") {
            cfg.explicitEmitFlag = true;
            cfg.emitSymtab = true;
        } else if (arg == "--emit-ir") {
            cfg.explicitEmitFlag = true;
            cfg.emitIR = true;
        } else if (arg == "--emit-opt-ir") {
            cfg.explicitEmitFlag = true;
            cfg.emitOptIR = true;
        } else if (arg == "--emit-asm") {
            cfg.explicitEmitFlag = true;
            cfg.emitAsm = true;
        } else if (arg == "--prep-only") {
            cfg.prepOnly = true;
            cfg.explicitEmitFlag = true;
            cfg.emitPrep = true;
        } else if (arg == "--print-tokens") {
            cfg.printTokens = true;
        } else if (arg == "--print-ast") {
            cfg.printAst = true;
        } else if (arg == "--print-symtab") {
            cfg.printSymtab = true;
        } else if (arg == "--print-ir") {
            cfg.printIR = true;
        } else if (arg == "--print-opt-ir") {
            cfg.printOptIR = true;
        } else if (arg == "--print-asm") {
            cfg.printAsm = true;
        } else if (arg == "--itemize") {
            cfg.itemizeLayout = true;
        } else if (arg == "--stats") {
            cfg.showStats = true;
        } else if (!arg.empty() && arg[0] == '-') {
            res.ok = false;
            res.errorMessage = "unknown option '" + arg + "'";
            return res;
        } else {
            if (!cfg.inputFile.empty()) {
                res.ok = false;
                res.errorMessage = "multiple input files are not supported ('" + arg + "')";
                return res;
            }
            cfg.inputFile = arg;
        }
    }

    if (cfg.inputFile.empty()) {
        res.ok = false;
        res.errorMessage = "no input .citu file specified";
        return res;
    }

    cfg.displayName = getFileName(cfg.inputFile);
    std::string inputStem = getStemPath(cfg.inputFile);

    if (explicitOutputFile) {
        cfg.artifactStem = getStemPath(cfg.outputFile);
    } else {
        cfg.artifactStem = inputStem;
        if (cfg.stopAtAsm) {
            cfg.outputFile = inputStem + ".s";
        } else if (cfg.compileOnly) {
            cfg.outputFile = inputStem + ".o";
        } else {
            cfg.outputFile = inputStem + ".out";
        }
    }

    // Preserve default full artifact emission when no explicit --emit-* or -S/-c flag is given
    if (!cfg.explicitEmitFlag && !cfg.compileOnly) {
        cfg.emitPrep = cfg.emitTokens = cfg.emitParseTree = cfg.emitAst = true;
        cfg.emitSymtab = cfg.emitIR = true;
        cfg.emitOptIR = (cfg.optLevel >= 1);
        cfg.emitAsm = true;
    }

    return res;
}

} // namespace citu

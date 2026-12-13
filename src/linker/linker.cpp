#include "../../include/linker/linker.hpp"
#include "../../include/cli/binary_itemizer.hpp"

#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace citu {

std::string Linker::shellQuote(const std::string& s) {
    std::string out = "'";
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\'') {
            out += "'\\''";
        } else {
            out += s[i];
        }
    }
    out += "'";
    return out;
}

bool Linker::runCaptureCommand(const std::string& cmd, std::string& outText) {
    outText.clear();
    FILE* pipe = popen(cmd.c_str(), "r");
    if (pipe == nullptr) return false;
    char buf[512];
    while (std::fgets(buf, sizeof(buf), pipe) != nullptr) {
        outText += buf;
    }
    int status = pclose(pipe);
    return (status == 0);
}

std::string Linker::trimLine(const std::string& s) {
    size_t end = s.size();
    while (end > 0 && (s[end - 1] == '\n' || s[end - 1] == '\r' ||
                       s[end - 1] == ' ' || s[end - 1] == '\t')) {
        --end;
    }
    return s.substr(0, end);
}

std::string Linker::detectMacOSSDKPath() {
    std::string sdk;
    if (runCaptureCommand("xcrun -sdk macosx --show-sdk-path 2>/dev/null", sdk)) {
        return trimLine(sdk);
    }
    return "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk";
}

bool Linker::link(const ObjectFileInfo& objInfo,
                  const std::string& executablePath,
                  LinkMap& outLinkMap,
                  ErrorList& errors,
                  bool verbose) {
    outLinkMap = LinkMap();
    outLinkMap.objectPath = objInfo.objectPath;
    outLinkMap.executablePath = executablePath;
    outLinkMap.entrySymbol = "_main";
    outLinkMap.objectBytes = objInfo.objectSizeBytes;

    // 1. Audit symbols & verify entry symbol _main is defined
    bool hasMain = false;
    for (size_t i = 0; i < objInfo.symbols.size(); ++i) {
        const ObjectSymbol& sym = objInfo.symbols[i];
        if (sym.isDefined) {
            outLinkMap.resolvedLocals.push_back(sym);
            if (sym.name == "_main") {
                hasMain = true;
            }
        } else {
            outLinkMap.resolvedExternals.push_back(sym);
        }
    }

    if (!hasMain) {
        errors.reportError(ErrorPhase::Semantic, objInfo.objectPath, 1, 1,
                           "linker error: undefined entry symbol '_main'");
        return false;
    }

    for (size_t i = 0; i < objInfo.relocations.size(); ++i) {
        outLinkMap.relocations.push_back(objInfo.relocations[i]);
    }

    outLinkMap.sdkPath = detectMacOSSDKPath();
    outLinkMap.linkedLibraries.push_back("libSystem.tbd");

    // 2. Invoke macOS AArch64 Mach-O linker against libSystem
    std::string cmd = "ld -arch arm64 -platform_version macos 14.0 14.0"
                      " -syslibroot " + shellQuote(outLinkMap.sdkPath) +
                      " -lSystem -e _main " + shellQuote(objInfo.objectPath) +
                      " -o " + shellQuote(executablePath) + " 2>&1";
    if (verbose) {
        std::cout << "[cituc] Link: " << cmd << "\n";
    }

    std::string ldOutput;
    if (!runCaptureCommand(cmd, ldOutput)) {
        errors.reportError(ErrorPhase::Semantic, objInfo.objectPath, 1, 1,
                           "Mach-O linker failed: " + ldOutput);
        return false;
    }

    outLinkMap.executableBytes = BinaryItemizer::queryFileSizeBytes(executablePath);
    return true;
}

std::string Linker::formatLinkMap(const LinkMap& map) {
    std::ostringstream out;
    out << "========================================================================\n";
    out << "  Citu Compiler (cituc) — Mach-O ARM64 Link Map & Relocation Audit\n";
    out << "========================================================================\n";
    out << "Object File        : " << map.objectPath
        << " (" << map.objectBytes << " bytes)\n";
    out << "Executable Output  : " << map.executablePath
        << " (" << map.executableBytes << " bytes)\n";
    out << "Entry Point        : " << map.entrySymbol << "\n";
    out << "Target Architecture: arm64 (Apple Silicon Mach-O)\n";
    out << "macOS SDK Root     : " << map.sdkPath << "\n";
    out << "Linked Libraries   : ";
    for (size_t i = 0; i < map.linkedLibraries.size(); ++i) {
        if (i > 0) out << ", ";
        out << map.linkedLibraries[i];
    }
    out << "\n\n";

    out << "[1] Resolved Local Symbols (" << map.resolvedLocals.size() << ")\n";
    out << "------------------------------------------------------------------------\n";
    out << "  Offset (Hex)     | Scope  | Section          | Symbol\n";
    out << "  -----------------+--------+------------------+-------------------------\n";
    for (size_t i = 0; i < map.resolvedLocals.size(); ++i) {
        const ObjectSymbol& s = map.resolvedLocals[i];
        std::ostringstream hexOff;
        hexOff << "0x" << std::hex << std::setw(14) << std::setfill('0') << s.offset;
        out << "  " << hexOff.str() << " | "
            << std::left << std::setw(6) << std::setfill(' ')
            << (s.isExternal ? "global" : "local") << " | "
            << std::setw(16) << s.section << " | "
            << s.name << "\n";
    }
    out << "\n";

    out << "[2] Resolved External Runtime Symbols (" << map.resolvedExternals.size() << ")\n";
    out << "------------------------------------------------------------------------\n";
    out << "  Symbol               | Source Library   | Status\n";
    out << "  ---------------------+------------------+-------------------------\n";
    for (size_t i = 0; i < map.resolvedExternals.size(); ++i) {
        out << "  " << std::left << std::setw(20) << map.resolvedExternals[i].name
            << " | libSystem.tbd    | resolved (dynamic stub)\n";
    }
    out << "\n";

    out << "[3] Audited Mach-O ARM64 Relocations (" << map.relocations.size() << " entries)\n";
    out << "------------------------------------------------------------------------\n";
    out << "  Offset     | Section       | PC-Rel | Len | Type                    | Target\n";
    out << "  -----------+---------------+--------+-----+-------------------------+------------------\n";
    for (size_t i = 0; i < map.relocations.size(); ++i) {
        const RelocationEntry& r = map.relocations[i];
        std::ostringstream hexOff;
        hexOff << "0x" << std::hex << std::setw(8) << std::setfill('0') << r.offset;
        out << "  " << hexOff.str() << " | "
            << std::left << std::setw(13) << std::setfill(' ') << r.section << " | "
            << std::setw(6) << (r.pcRelative ? "yes" : "no") << " | "
            << std::setw(3) << r.lengthBytes << " | "
            << std::setw(23) << r.relocType << " | "
            << r.symbolName << "\n";
    }
    out << "========================================================================\n";
    return out.str();
}

bool Linker::writeLinkMapFile(const LinkMap& map,
                              const std::string& outputPath,
                              ErrorList& errors) {
    std::ofstream out(outputPath);
    if (!out.is_open()) {
        errors.reportError(ErrorPhase::Semantic, outputPath, 1, 1,
                           "unable to write link map '" + outputPath + "'");
        return false;
    }
    out << formatLinkMap(map);
    return true;
}

} // namespace citu

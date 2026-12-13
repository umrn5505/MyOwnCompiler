#include "../../include/linker/object_builder.hpp"
#include "../../include/cli/binary_itemizer.hpp"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>

namespace citu {

const ObjectSymbol* ObjectFileInfo::findSymbol(const std::string& name) const {
    for (size_t i = 0; i < symbols.size(); ++i) {
        if (symbols[i].name == name) {
            return &symbols[i];
        }
    }
    return nullptr;
}

std::string ObjectBuilder::shellQuote(const std::string& s) {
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

bool ObjectBuilder::runCaptureCommand(const std::string& cmd, std::string& outText) {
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

std::string ObjectBuilder::normalizeRelocType(const std::string& rawType) {
    if (rawType == "0" || rawType == "UNSIGNED")     return "ARM64_RELOC_UNSIGNED";
    if (rawType == "1" || rawType == "SUBTRACTOR")   return "ARM64_RELOC_SUBTRACTOR";
    if (rawType == "2" || rawType == "BRANCH26" || rawType == "BR26")
        return "ARM64_RELOC_BRANCH26";
    if (rawType == "3" || rawType == "PAGE21")
        return "ARM64_RELOC_PAGE21";
    if (rawType == "4" || rawType == "PAGEOFF12" || rawType == "PAGOF12")
        return "ARM64_RELOC_PAGEOFF12";
    if (rawType == "5" || rawType == "GOT_LOAD_PAGE21" || rawType == "GOTLDP21")
        return "ARM64_RELOC_GOT_LOAD_PAGE21";
    if (rawType == "6" || rawType == "GOT_LOAD_PAGEOFF12" || rawType == "GOTLDPO12")
        return "ARM64_RELOC_GOT_LOAD_PAGEOFF12";
    if (rawType == "7" || rawType == "POINTER_TO_GOT")
        return "ARM64_RELOC_POINTER_TO_GOT";
    if (rawType.find("ARM64_RELOC_") == 0) return rawType;
    return "ARM64_RELOC_" + rawType;
}

std::string ObjectBuilder::mapNmTypeToSection(char typeChar,
                                              bool& outExternal,
                                              bool& outDefined) {
    outDefined = (typeChar != 'U' && typeChar != 'u');
    outExternal = (typeChar >= 'A' && typeChar <= 'Z');

    switch (typeChar) {
        case 'T':
        case 't':
            return "__TEXT,__text";
        case 'D':
        case 'd':
            return "__DATA,__data";
        case 'B':
        case 'b':
            return "__DATA,__bss";
        case 'S':
        case 's':
            return "__TEXT,__const";
        case 'U':
        case 'u':
            return "UNDEF";
        default:
            return "OTHER";
    }
}

void ObjectBuilder::auditSymbols(const std::string& objectPath, ObjectFileInfo& info) {
    std::string nmOut;
    if (!runCaptureCommand("nm -n " + shellQuote(objectPath) + " 2>/dev/null", nmOut)) {
        return;
    }

    std::istringstream iss(nmOut);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty()) continue;

        std::istringstream ls(line);
        std::string tok1, tok2, tok3;
        if (!(ls >> tok1)) continue;

        uint64_t addr = 0;
        char typeChar = '?';
        std::string symName;

        if (tok1.size() == 1 && (tok1[0] == 'U' || tok1[0] == 'u')) {
            // Undefined symbol line: "                 U _printf"
            typeChar = tok1[0];
            if (!(ls >> symName)) continue;
        } else {
            // Defined symbol line: "00000000000000f8 T _main"
            if (!(ls >> tok2 >> tok3)) continue;
            try {
                addr = std::stoull(tok1, nullptr, 16);
            } catch (...) {
                addr = 0;
            }
            typeChar = tok2.empty() ? '?' : tok2[0];
            symName = tok3;
        }

        // Skip assembler-internal temporary labels (ltmp0, ltmp1, ...)
        if (symName.find("ltmp") == 0) continue;

        bool isExt = false;
        bool isDef = false;
        std::string sec = mapNmTypeToSection(typeChar, isExt, isDef);
        if (sec == "__TEXT,__const" && symName.find("L_.str.") == 0) {
            sec = "__TEXT,__cstring";
        }
        info.symbols.push_back(ObjectSymbol(symName, sec, addr, isExt, isDef));
    }
}

void ObjectBuilder::auditRelocations(const std::string& objectPath, ObjectFileInfo& info) {
    std::string otOut;
    if (!runCaptureCommand("otool -rv " + shellQuote(objectPath) + " 2>/dev/null", otOut)) {
        return;
    }

    std::istringstream iss(otOut);
    std::string line;
    std::string currentSection = "__TEXT,__text";

    while (std::getline(iss, line)) {
        if (line.empty()) continue;

        // Track section header: "Relocation information (__TEXT,__text) 124 entries"
        size_t lp = line.find('(');
        size_t rp = line.find(')');
        if (line.find("Relocation information") != std::string::npos &&
            lp != std::string::npos && rp != std::string::npos && rp > lp + 1) {
            currentSection = line.substr(lp + 1, rp - lp - 1);
            continue;
        }
        if (line.find("address") == 0 || line.find(':') != std::string::npos) {
            continue;
        }

        // Row format: "000005ac True  long   True   BRANCH26 False    _printf"
        std::istringstream ls(line);
        std::string addrTok, pcrelTok, lenTok, extTok, typeTok, scatTok, symTok;
        if (!(ls >> addrTok >> pcrelTok >> lenTok >> extTok >> typeTok >> scatTok >> symTok)) {
            continue;
        }

        RelocationEntry rel;
        try {
            rel.offset = std::stoull(addrTok, nullptr, 16);
        } catch (...) {
            continue;
        }
        rel.section = currentSection;
        rel.pcRelative = (pcrelTok == "True" || pcrelTok == "1");
        if (lenTok == "quad" || lenTok == "3") rel.lengthBytes = 8;
        else if (lenTok == "word" || lenTok == "1") rel.lengthBytes = 2;
        else if (lenTok == "byte" || lenTok == "0") rel.lengthBytes = 1;
        else rel.lengthBytes = 4;

        rel.relocType = normalizeRelocType(typeTok);
        rel.symbolName = symTok;
        info.relocations.push_back(rel);
    }
}

bool ObjectBuilder::assemble(const std::string& asmPath,
                             const std::string& objectPath,
                             ObjectFileInfo& outInfo,
                             ErrorList& errors,
                             bool verbose) {
    outInfo = ObjectFileInfo();
    outInfo.asmPath = asmPath;
    outInfo.objectPath = objectPath;

    std::string cmd = "as -arch arm64 " + shellQuote(asmPath) +
                      " -o " + shellQuote(objectPath) + " 2>&1";
    if (verbose) {
        std::cout << "[cituc] Assemble: " << cmd << "\n";
    }

    std::string asOutput;
    if (!runCaptureCommand(cmd, asOutput)) {
        errors.reportError(ErrorPhase::Semantic, asmPath, 1, 1,
                           "ARM64 assembler failed: " + asOutput);
        return false;
    }

    outInfo.objectSizeBytes = BinaryItemizer::queryFileSizeBytes(objectPath);
    auditSymbols(objectPath, outInfo);
    auditRelocations(objectPath, outInfo);
    return true;
}

} // namespace citu

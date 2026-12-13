#ifndef CITU_OBJECT_BUILDER_HPP
#define CITU_OBJECT_BUILDER_HPP

#include "../common/error_reporter.hpp"
#include "../common/node_list.hpp"
#include <cstdint>
#include <string>

namespace citu {

// ============================================================================
// ObjectSymbol — Symbol Table Entry Audited from Mach-O Object File (.o)
// ============================================================================
struct ObjectSymbol {
    std::string name;
    std::string section;    // "__TEXT,__text", "__TEXT,__cstring", "__DATA,__data", "UNDEF"
    uint64_t    offset;     // Section/symbol address offset in the .o file
    bool        isExternal; // True if global/exported or external undefined
    bool        isDefined;  // False for UNDEF symbols resolved at link time

    ObjectSymbol()
        : name(""), section(""), offset(0), isExternal(false), isDefined(false) {}

    ObjectSymbol(const std::string& n,
                 const std::string& sec,
                 uint64_t off,
                 bool ext,
                 bool def)
        : name(n), section(sec), offset(off), isExternal(ext), isDefined(def) {}
};

// ============================================================================
// RelocationEntry — Mach-O ARM64 Relocation Record Audited from .o
// ============================================================================
struct RelocationEntry {
    uint64_t    offset;      // Byte offset inside section
    std::string section;     // e.g. "__TEXT,__text"
    std::string symbolName;  // Target symbol name (e.g. "_printf", "L_.str.0")
    std::string relocType;   // "ARM64_RELOC_BRANCH26", "ARM64_RELOC_PAGE21", "ARM64_RELOC_PAGEOFF12", ...
    bool        pcRelative;
    int         lengthBytes; // 4 for long, 8 for quad

    RelocationEntry()
        : offset(0),
          section(""),
          symbolName(""),
          relocType(""),
          pcRelative(false),
          lengthBytes(4) {}
};

// ============================================================================
// ObjectFileInfo — Complete Assembled Mach-O Relocatable Object Summary
// ============================================================================
struct ObjectFileInfo {
    std::string               asmPath;
    std::string               objectPath;
    long long                 objectSizeBytes;
    NodeList<ObjectSymbol>    symbols;
    NodeList<RelocationEntry> relocations;

    ObjectFileInfo()
        : asmPath(""),
          objectPath(""),
          objectSizeBytes(-1),
          symbols(),
          relocations() {}

    const ObjectSymbol* findSymbol(const std::string& name) const;
};

// ============================================================================
// ObjectBuilder — Assembles ARM64 .s -> Mach-O .o & Audits Symbols/Relocations
// Uses Apple's ARM64 assembler (`as -arch arm64`) and audits the produced
// Mach-O relocatable object via `nm` and `otool -rv`.
// ============================================================================
class ObjectBuilder {
private:
    static std::string shellQuote(const std::string& s);
    static bool runCaptureCommand(const std::string& cmd, std::string& outText);
    static std::string normalizeRelocType(const std::string& rawType);
    static std::string mapNmTypeToSection(char typeChar, bool& outExternal, bool& outDefined);

    static void auditSymbols(const std::string& objectPath, ObjectFileInfo& info);
    static void auditRelocations(const std::string& objectPath, ObjectFileInfo& info);

public:
    static bool assemble(const std::string& asmPath,
                         const std::string& objectPath,
                         ObjectFileInfo& outInfo,
                         ErrorList& errors,
                         bool verbose = false);
};

} // namespace citu

#endif // CITU_OBJECT_BUILDER_HPP

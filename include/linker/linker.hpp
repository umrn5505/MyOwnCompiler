#ifndef CITU_LINKER_HPP
#define CITU_LINKER_HPP

#include "../common/error_reporter.hpp"
#include "../common/node_list.hpp"
#include "object_builder.hpp"
#include <string>

namespace citu {

// ============================================================================
// LinkMap — Audited Symbol Resolution & Relocation Map (<filename>.linkmap)
// Built strictly on NodeList<T> (zero STL container wrappers).
// ============================================================================
struct LinkMap {
    std::string               objectPath;
    std::string               executablePath;
    std::string               entrySymbol;
    std::string               sdkPath;
    NodeList<ObjectSymbol>    resolvedLocals;
    NodeList<ObjectSymbol>    resolvedExternals;
    NodeList<RelocationEntry> relocations;
    NodeList<std::string>     linkedLibraries;
    long long                 objectBytes;
    long long                 executableBytes;

    LinkMap()
        : objectPath(""),
          executablePath(""),
          entrySymbol("_main"),
          sdkPath(""),
          resolvedLocals(),
          resolvedExternals(),
          relocations(),
          linkedLibraries(),
          objectBytes(-1),
          executableBytes(-1) {}
};

// ============================================================================
// Linker — macOS Apple Silicon (AArch64 / Mach-O) Linker & LinkMap Emitter
// Resolves local/external symbols, invokes Apple `ld` against libSystem.tbd,
// produces a standalone executable (supporting .out, .exe, or custom -o names),
// and serializes `<stem>.linkmap`.
// ============================================================================
class Linker {
private:
    static std::string shellQuote(const std::string& s);
    static bool runCaptureCommand(const std::string& cmd, std::string& outText);
    static std::string trimLine(const std::string& s);
    static std::string detectMacOSSDKPath();

public:
    // Link an assembled Mach-O .o into a standalone native macOS executable
    static bool link(const ObjectFileInfo& objInfo,
                     const std::string& executablePath,
                     LinkMap& outLinkMap,
                     ErrorList& errors,
                     bool verbose = false);

    // Format audited LinkMap as human-readable .linkmap text
    static std::string formatLinkMap(const LinkMap& map);

    // Write .linkmap file to disk
    static bool writeLinkMapFile(const LinkMap& map,
                                 const std::string& outputPath,
                                 ErrorList& errors);
};

} // namespace citu

#endif // CITU_LINKER_HPP

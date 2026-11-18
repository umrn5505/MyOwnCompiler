#include "../../include/lexer/preprocessor.hpp"
#include <cctype>
#include <fstream>
#include <sstream>

namespace citu {

Preprocessor::Preprocessor(ErrorList& errors)
    : errors_(errors), activeStack_(nullptr), includedOnce_(nullptr) {}

Preprocessor::~Preprocessor() {
    clearList(activeStack_);
    clearList(includedOnce_);
}

bool Preprocessor::isInList(IncludeNode* head, const std::string& key) const {
    for (IncludeNode* curr = head; curr != nullptr; curr = curr->next) {
        if (curr->path == key) {
            return true;
        }
    }
    return false;
}

void Preprocessor::pushList(IncludeNode*& head, const std::string& key) {
    head = new IncludeNode(key, head);
}

void Preprocessor::popList(IncludeNode*& head) {
    if (head != nullptr) {
        IncludeNode* temp = head;
        head = head->next;
        delete temp;
    }
}

void Preprocessor::clearList(IncludeNode*& head) {
    while (head != nullptr) {
        popList(head);
    }
}

std::string Preprocessor::extractFilename(const std::string& path) {
    size_t pos = path.find_last_of("/\\");
    if (pos == std::string::npos) {
        return path;
    }
    return path.substr(pos + 1);
}

std::string Preprocessor::trimRight(const std::string& s) {
    size_t end = s.size();
    while (end > 0 && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r')) {
        --end;
    }
    return s.substr(0, end);
}

std::string Preprocessor::trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r')) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string Preprocessor::resolveIncludePath(const std::string& currentFilePath,
                                             const std::string& includeTarget) const {
    // 1. Relative to current file's directory
    size_t slashPos = currentFilePath.find_last_of("/\\");
    if (slashPos != std::string::npos) {
        std::string dir = currentFilePath.substr(0, slashPos + 1);
        std::string candidate = dir + includeTarget;
        std::ifstream f(candidate);
        if (f.good()) {
            return candidate;
        }
    }

    // 2. Direct path as written
    {
        std::ifstream f(includeTarget);
        if (f.good()) {
            return includeTarget;
        }
    }

    // 3. Fallback search in examples/ and doc/examples/
    const char* fallbackDirs[] = {"examples/", "doc/examples/", "../examples/", "../doc/examples/"};
    for (const char* dir : fallbackDirs) {
        std::string candidate = std::string(dir) + includeTarget;
        std::ifstream f(candidate);
        if (f.good()) {
            return candidate;
        }
    }

    return includeTarget;
}

// Strips // and /* ... */ comments while preserving exact line numbers and string/char literals
std::string Preprocessor::stripComments(const std::string& rawSource,
                                        const std::string& displayFile) {
    std::string normalized;
    normalized.reserve(rawSource.size());
    for (size_t i = 0; i < rawSource.size(); ++i) {
        if (rawSource[i] == '\r') {
            if (i + 1 < rawSource.size() && rawSource[i + 1] == '\n') {
                ++i;
            }
            normalized.push_back('\n');
        } else {
            normalized.push_back(rawSource[i]);
        }
    }

    std::string out;
    out.reserve(normalized.size());

    int line = 1;
    int col = 1;
    size_t i = 0;
    const size_t n = normalized.size();

    while (i < n) {
        char c = normalized[i];
        char next = (i + 1 < n) ? normalized[i + 1] : '\0';

        // Handle string literal "..." (do not strip // or /* inside strings)
        if (c == '"') {
            out.push_back(c);
            ++i;
            ++col;
            while (i < n && normalized[i] != '"' && normalized[i] != '\n') {
                if (normalized[i] == '\\' && i + 1 < n && normalized[i + 1] != '\n') {
                    out.push_back(normalized[i]);
                    out.push_back(normalized[i + 1]);
                    i += 2;
                    col += 2;
                } else {
                    out.push_back(normalized[i]);
                    ++i;
                    ++col;
                }
            }
            if (i < n && normalized[i] == '"') {
                out.push_back(normalized[i]);
                ++i;
                ++col;
            }
            continue;
        }

        // Handle char literal '...' (do not strip // or /* inside char literals)
        if (c == '\'') {
            out.push_back(c);
            ++i;
            ++col;
            while (i < n && normalized[i] != '\'' && normalized[i] != '\n') {
                if (normalized[i] == '\\' && i + 1 < n && normalized[i + 1] != '\n') {
                    out.push_back(normalized[i]);
                    out.push_back(normalized[i + 1]);
                    i += 2;
                    col += 2;
                } else {
                    out.push_back(normalized[i]);
                    ++i;
                    ++col;
                }
            }
            if (i < n && normalized[i] == '\'') {
                out.push_back(normalized[i]);
                ++i;
                ++col;
            }
            continue;
        }

        // Handle single-line comment //
        if (c == '/' && next == '/') {
            i += 2;
            col += 2;
            while (i < n && normalized[i] != '\n') {
                ++i;
                ++col;
            }
            continue;
        }

        // Handle multi-line comment /* ... */
        if (c == '/' && next == '*') {
            int startLine = line;
            int startCol = col;
            i += 2;
            col += 2;
            bool closed = false;
            bool hadNewline = false;

            while (i < n) {
                if (normalized[i] == '*' && i + 1 < n && normalized[i + 1] == '/') {
                    i += 2;
                    col += 2;
                    closed = true;
                    break;
                }
                if (normalized[i] == '\n') {
                    out.push_back('\n');
                    ++line;
                    col = 1;
                    hadNewline = true;
                } else {
                    ++col;
                }
                ++i;
            }

            if (!closed) {
                errors_.reportError(ErrorPhase::Preprocessor, displayFile,
                                    startLine, startCol,
                                    "unterminated multi-line comment '/*' (reached end of file)");
            } else if (!hadNewline) {
                // Single-line /* ... */ is replaced with a single space to keep tokens separated
                out.push_back(' ');
            }
            continue;
        }

        // Normal character
        out.push_back(c);
        if (c == '\n') {
            ++line;
            col = 1;
        } else {
            ++col;
        }
        ++i;
    }

    return out;
}

// Token-aware whole-word macro substitution outside string and char literals
std::string Preprocessor::expandMacrosInLine(const std::string& line, int depth) const {
    if (depth >= MAX_MACRO_EXPANSION_DEPTH || macros_.size() == 0) {
        return line;
    }

    std::string result;
    result.reserve(line.size());
    bool anyReplaced = false;

    size_t i = 0;
    const size_t n = line.size();

    while (i < n) {
        char c = line[i];

        // Preserve string literals untouched
        if (c == '"') {
            result.push_back(c);
            ++i;
            while (i < n && line[i] != '"') {
                if (line[i] == '\\' && i + 1 < n) {
                    result.push_back(line[i]);
                    result.push_back(line[i + 1]);
                    i += 2;
                } else {
                    result.push_back(line[i]);
                    ++i;
                }
            }
            if (i < n && line[i] == '"') {
                result.push_back(line[i]);
                ++i;
            }
            continue;
        }

        // Preserve character literals untouched
        if (c == '\'') {
            result.push_back(c);
            ++i;
            while (i < n && line[i] != '\'') {
                if (line[i] == '\\' && i + 1 < n) {
                    result.push_back(line[i]);
                    result.push_back(line[i + 1]);
                    i += 2;
                } else {
                    result.push_back(line[i]);
                    ++i;
                }
            }
            if (i < n && line[i] == '\'') {
                result.push_back(line[i]);
                ++i;
            }
            continue;
        }

        // Check whole-word identifier for macro match
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            size_t start = i;
            while (i < n && (std::isalnum(static_cast<unsigned char>(line[i])) || line[i] == '_')) {
                ++i;
            }
            std::string word = line.substr(start, i - start);
            std::string replacement;
            if (macros_.lookup(word, replacement) && replacement != word) {
                result += replacement;
                anyReplaced = true;
            } else {
                result += word;
            }
            continue;
        }

        result.push_back(c);
        ++i;
    }

    if (anyReplaced) {
        return expandMacrosInLine(result, depth + 1);
    }
    return result;
}

std::string Preprocessor::processSourceInternal(const std::string& sourceCode,
                                                const std::string& physicalPath,
                                                const std::string& displayFile,
                                                int includeDepth) {
    if (includeDepth > MAX_INCLUDE_DEPTH) {
        errors_.reportError(ErrorPhase::Preprocessor, displayFile, 1, 1,
                            "maximum #include recursion depth exceeded (" +
                            std::to_string(MAX_INCLUDE_DEPTH) + ")");
        return "";
    }

    std::string commentFree = stripComments(sourceCode, displayFile);
    std::ostringstream out;
    out << "#line 1 \"" << displayFile << "\"\n";

    size_t pos = 0;
    int lineNum = 1;
    const size_t len = commentFree.size();

    while (pos <= len) {
        size_t nlPos = commentFree.find('\n', pos);
        bool hasNewline = (nlPos != std::string::npos);
        std::string rawLine = hasNewline
                                  ? commentFree.substr(pos, nlPos - pos)
                                  : commentFree.substr(pos);

        std::string trimmedRight = trimRight(rawLine);
        std::string trimmedBoth = trim(trimmedRight);

        // Check if this line is a preprocessor directive starting with '#'
        if (!trimmedBoth.empty() && trimmedBoth[0] == '#') {
            size_t i = 1;
            while (i < trimmedBoth.size() && (trimmedBoth[i] == ' ' || trimmedBoth[i] == '\t')) {
                ++i;
            }
            size_t kwStart = i;
            while (i < trimmedBoth.size() && std::isalpha(static_cast<unsigned char>(trimmedBoth[i]))) {
                ++i;
            }
            std::string directive = trimmedBoth.substr(kwStart, i - kwStart);
            std::string rest = trim(trimmedBoth.substr(i));

            if (directive == "include") {
                if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"') {
                    std::string includeName = rest.substr(1, rest.size() - 2);
                    if (includeName.empty()) {
                        errors_.reportError(ErrorPhase::Preprocessor, displayFile, lineNum, 1,
                                            "empty filename in #include directive");
                    } else {
                        std::string resolvedPath = resolveIncludePath(physicalPath, includeName);
                        std::string canonicalKey = extractFilename(includeName);

                        if (isInList(activeStack_, canonicalKey) || isInList(activeStack_, resolvedPath)) {
                            errors_.reportError(ErrorPhase::Preprocessor, displayFile, lineNum, 1,
                                                "circular #include detected for '" + includeName + "'");
                        } else if (!isInList(includedOnce_, canonicalKey)) {
                            std::ifstream incFile(resolvedPath);
                            if (!incFile.is_open()) {
                                errors_.reportError(ErrorPhase::Preprocessor, displayFile, lineNum, 1,
                                                    "cannot open #include file '" + includeName + "'");
                            } else {
                                std::ostringstream incBuf;
                                incBuf << incFile.rdbuf();
                                pushList(includedOnce_, canonicalKey);
                                pushList(activeStack_, canonicalKey);
                                std::string incPrep = processSourceInternal(
                                    incBuf.str(), resolvedPath, includeName, includeDepth + 1);
                                popList(activeStack_);

                                out << incPrep;
                                if (!incPrep.empty() && incPrep.back() != '\n') {
                                    out << "\n";
                                }
                                out << "#line " << (lineNum + 1) << " \"" << displayFile << "\"\n";
                            }
                        } else {
                            // Already included once; keep line numbers synced
                            out << "\n";
                        }
                    }
                } else {
                    errors_.reportError(ErrorPhase::Preprocessor, displayFile, lineNum, 1,
                                        "malformed #include directive; expected #include \"filename.citu\"");
                    out << "\n";
                }
            } else if (directive == "define") {
                if (rest.empty()) {
                    errors_.reportError(ErrorPhase::Preprocessor, displayFile, lineNum, 1,
                                        "malformed #define directive; missing macro name");
                } else {
                    size_t mEnd = 0;
                    if (std::isalpha(static_cast<unsigned char>(rest[0])) || rest[0] == '_') {
                        while (mEnd < rest.size() &&
                               (std::isalnum(static_cast<unsigned char>(rest[mEnd])) || rest[mEnd] == '_')) {
                            ++mEnd;
                        }
                    }
                    if (mEnd == 0) {
                        errors_.reportError(ErrorPhase::Preprocessor, displayFile, lineNum, 1,
                                            "invalid macro name in #define directive");
                    } else {
                        std::string macroName = rest.substr(0, mEnd);
                        std::string macroVal = trim(rest.substr(mEnd));
                        if (macroVal.empty()) {
                            errors_.reportError(ErrorPhase::Preprocessor, displayFile, lineNum, 1,
                                                "macro '" + macroName + "' in #define requires a replacement value");
                        } else {
                            macros_.define(macroName, macroVal);
                        }
                    }
                }
                // Emit blank line in place of #define so subsequent line numbers never shift
                out << "\n";
            } else {
                errors_.reportError(ErrorPhase::Preprocessor, displayFile, lineNum, 1,
                                    "unknown preprocessor directive '#" + directive + "'");
                out << "\n";
            }
        } else {
            // Normal source line: expand macros and preserve exact line ending
            std::string expanded = trimRight(expandMacrosInLine(trimmedRight));
            out << expanded;
            if (hasNewline) {
                out << "\n";
            }
        }

        if (!hasNewline) {
            break;
        }
        pos = nlPos + 1;
        ++lineNum;
        if (pos == len) {
            break;
        }
    }

    return out.str();
}

std::string Preprocessor::processFile(const std::string& filePath,
                                      const std::string& displayFile) {
    std::ifstream in(filePath);
    std::string disp = displayFile.empty() ? extractFilename(filePath) : displayFile;
    if (!in.is_open()) {
        errors_.reportError(ErrorPhase::Preprocessor, disp, 1, 1,
                            "unable to open source file '" + filePath + "'");
        return "";
    }
    std::ostringstream buf;
    buf << in.rdbuf();

    clearList(activeStack_);
    clearList(includedOnce_);
    macros_.clear();

    std::string canonicalKey = extractFilename(disp);
    pushList(includedOnce_, canonicalKey);
    pushList(activeStack_, canonicalKey);
    std::string res = processSourceInternal(buf.str(), filePath, disp, 0);
    popList(activeStack_);
    return res;
}

std::string Preprocessor::processString(const std::string& sourceCode,
                                        const std::string& virtualFileName,
                                        const std::string& baseDirPath) {
    clearList(activeStack_);
    clearList(includedOnce_);
    macros_.clear();

    std::string canonicalKey = extractFilename(virtualFileName);
    std::string physicalPath = baseDirPath + "/" + virtualFileName;
    pushList(includedOnce_, canonicalKey);
    pushList(activeStack_, canonicalKey);
    std::string res = processSourceInternal(sourceCode, physicalPath, virtualFileName, 0);
    popList(activeStack_);
    return res;
}

bool Preprocessor::writePrepFile(const std::string& prepContent,
                                 const std::string& outputPath,
                                 ErrorList& errors) {
    std::ofstream out(outputPath);
    if (!out.is_open()) {
        errors.reportError(ErrorPhase::Preprocessor, outputPath, 1, 1,
                           "unable to write preprocessed output file '" + outputPath + "'");
        return false;
    }
    out << prepContent;
    return true;
}

} // namespace citu

#ifndef CITU_PREPROCESSOR_HPP
#define CITU_PREPROCESSOR_HPP

#include "../common/error_reporter.hpp"
#include "../common/token.hpp"
#include <string>

namespace citu {

// Custom Hash Table for #define Macros (Separate Chaining + FNV-1a)
class MacroTable {
public:
    static constexpr size_t BUCKET_COUNT = 64;

private:
    struct Entry {
        std::string name;
        std::string value;
        Entry*      next;
        Entry(const std::string& n, const std::string& v, Entry* nx)
            : name(n), value(v), next(nx) {}
    };

    Entry* buckets_[BUCKET_COUNT];
    size_t size_;

public:
    MacroTable() : size_(0) {
        for (size_t i = 0; i < BUCKET_COUNT; ++i) {
            buckets_[i] = nullptr;
        }
    }

    ~MacroTable() {
        clear();
    }

    MacroTable(const MacroTable& other) : size_(0) {
        for (size_t i = 0; i < BUCKET_COUNT; ++i) {
            buckets_[i] = nullptr;
        }
        for (size_t i = 0; i < BUCKET_COUNT; ++i) {
            for (Entry* e = other.buckets_[i]; e != nullptr; e = e->next) {
                define(e->name, e->value);
            }
        }
    }

    MacroTable& operator=(const MacroTable& other) {
        if (this != &other) {
            clear();
            for (size_t i = 0; i < BUCKET_COUNT; ++i) {
                for (Entry* e = other.buckets_[i]; e != nullptr; e = e->next) {
                    define(e->name, e->value);
                }
            }
        }
        return *this;
    }

    void clear() {
        for (size_t i = 0; i < BUCKET_COUNT; ++i) {
            Entry* curr = buckets_[i];
            while (curr != nullptr) {
                Entry* next = curr->next;
                delete curr;
                curr = next;
            }
            buckets_[i] = nullptr;
        }
        size_ = 0;
    }

    void define(const std::string& name, const std::string& value) {
        size_t idx = KeywordMap::hashString(name) & (BUCKET_COUNT - 1);
        for (Entry* curr = buckets_[idx]; curr != nullptr; curr = curr->next) {
            if (curr->name == name) {
                curr->value = value;
                return;
            }
        }
        buckets_[idx] = new Entry(name, value, buckets_[idx]);
        ++size_;
    }

    bool lookup(const std::string& name, std::string& outValue) const {
        size_t idx = KeywordMap::hashString(name) & (BUCKET_COUNT - 1);
        for (Entry* curr = buckets_[idx]; curr != nullptr; curr = curr->next) {
            if (curr->name == name) {
                outValue = curr->value;
                return true;
            }
        }
        return false;
    }

    size_t size() const { return size_; }
};

class Preprocessor {
public:
    static constexpr int MAX_INCLUDE_DEPTH = 32;
    static constexpr int MAX_MACRO_EXPANSION_DEPTH = 16;

private:
    struct IncludeNode {
        std::string path;
        IncludeNode* next;
        IncludeNode(const std::string& p, IncludeNode* nx) : path(p), next(nx) {}
    };

    MacroTable   macros_;
    ErrorList&   errors_;
    IncludeNode* activeStack_;   // Tracks currently open #include chain (circular check)
    IncludeNode* includedOnce_;  // Built-in include guard set

    bool isInList(IncludeNode* head, const std::string& key) const;
    void pushList(IncludeNode*& head, const std::string& key);
    void popList(IncludeNode*& head);
    void clearList(IncludeNode*& head);

    std::string stripComments(const std::string& rawSource, const std::string& displayFile);
    std::string expandMacrosInLine(const std::string& line, int depth = 0) const;
    std::string resolveIncludePath(const std::string& currentFilePath,
                                   const std::string& includeTarget) const;
    static std::string extractFilename(const std::string& path);
    static std::string trimRight(const std::string& s);
    static std::string trim(const std::string& s);

    std::string processSourceInternal(const std::string& sourceCode,
                                      const std::string& physicalPath,
                                      const std::string& displayFile,
                                      int includeDepth);

public:
    explicit Preprocessor(ErrorList& errors);
    ~Preprocessor();

    Preprocessor(const Preprocessor&) = delete;
    Preprocessor& operator=(const Preprocessor&) = delete;

    // Preprocess a file from disk and return the .prep content string
    std::string processFile(const std::string& filePath,
                            const std::string& displayFile = "");

    // Preprocess an in-memory source string (used by unit tests and CLI)
    std::string processString(const std::string& sourceCode,
                              const std::string& virtualFileName = "input.citu",
                              const std::string& baseDirPath = ".");

    // Write the preprocessed output to <outputPath> (.prep)
    static bool writePrepFile(const std::string& prepContent,
                              const std::string& outputPath,
                              ErrorList& errors);

    const MacroTable& macros() const { return macros_; }
};

} // namespace citu

#endif // CITU_PREPROCESSOR_HPP

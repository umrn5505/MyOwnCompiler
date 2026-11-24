#ifndef CITU_SYMBOL_TABLE_HPP
#define CITU_SYMBOL_TABLE_HPP

#include "../common/error_reporter.hpp"
#include "../common/node_list.hpp"
#include "../common/token.hpp"
#include <cstddef>
#include <string>

namespace citu {

class ScopeTable;

enum class SymbolCategory {
    Variable,
    Array,
    Parameter,
    Function,
    StructType,
    Member
};

inline const char* symbolCategoryToString(SymbolCategory cat) {
    switch (cat) {
        case SymbolCategory::Variable:   return "variable";
        case SymbolCategory::Array:      return "array";
        case SymbolCategory::Parameter:  return "param";
        case SymbolCategory::Function:   return "function";
        case SymbolCategory::StructType: return "struct";
        case SymbolCategory::Member:     return "member";
    }
    return "unknown";
}

// ============================================================================
// SymbolEntry — Custom Symbol Record Stored in Each ScopeTable
// ============================================================================
struct SymbolEntry {
    std::string           name;
    SymbolCategory        category;
    std::string           dataType;        // "int", "float", "Item", or signature "void(string)"
    NodeList<int>         dimensions;      // Array dimensions (e.g. [2][3]), empty for scalars
    bool                  isConst;
    bool                  isStatic;
    std::string           file;
    int                   declarationLine;
    int                   declarationCol;
    int                   memoryOffset;    // Byte offset in stack frame (-1 if N/A)
    std::string           storageLabel;    // e.g. ".data:acceptReading.validCount" for static/global
    int                   byteSize;        // Total size in bytes
    int                   scopeId;

    // Function & Struct metadata
    std::string           returnType;
    NodeList<std::string> paramTypes;
    bool                  isPrototype;
    ScopeTable*           memberScope;     // Owned by SymbolTable for StructType entries
    bool                  isReferenced;

    SymbolEntry()
        : name(""),
          category(SymbolCategory::Variable),
          dataType(""),
          dimensions(),
          isConst(false),
          isStatic(false),
          file(""),
          declarationLine(0),
          declarationCol(0),
          memoryOffset(-1),
          storageLabel(""),
          byteSize(0),
          scopeId(0),
          returnType(""),
          paramTypes(),
          isPrototype(false),
          memberScope(nullptr),
          isReferenced(false) {}
};

// ============================================================================
// ScopeTable — Tree Node & Custom FNV-1a Separate-Chaining Hash Map
// Represents a single lexical '{}' scope linked to its parent and child scopes.
// ============================================================================
class ScopeTable {
public:
    static constexpr size_t BUCKET_COUNT = 32;

private:
    struct BucketNode {
        std::string key;
        SymbolEntry entry;
        BucketNode* next;

        BucketNode(const std::string& k, const SymbolEntry& e, BucketNode* n)
            : key(k), entry(e), next(n) {}
    };

    int                   scopeId_;
    std::string           label_;
    ScopeTable*           parentScope_;
    NodeList<ScopeTable*> childScopes_;
    BucketNode*           buckets_[BUCKET_COUNT];
    NodeList<std::string> insertionOrder_;
    size_t                symbolCount_;
    int                   nextByteOffset_;
    bool                  isFunctionScope_;

public:
    ScopeTable(int id,
               const std::string& label,
               ScopeTable* parent,
               bool isFuncScope = false);
    ~ScopeTable();

    ScopeTable(const ScopeTable&) = delete;
    ScopeTable& operator=(const ScopeTable&) = delete;

    // Insert a new symbol into this scope. Returns false if already declared in this scope.
    bool insert(const SymbolEntry& entry);

    // O(1) average lookup in THIS scope only
    SymbolEntry* lookupLocal(const std::string& name);
    const SymbolEntry* lookupLocal(const std::string& name) const;

    // Recursive lookup walking up the parentScope_ chain to global scope
    SymbolEntry* lookupChain(const std::string& name);
    const SymbolEntry* lookupChain(const std::string& name) const;

    void addChildScope(ScopeTable* child);
    int allocateOffset(int byteSize);

    int scopeId() const { return scopeId_; }
    int parentScopeId() const { return (parentScope_ != nullptr) ? parentScope_->scopeId_ : -1; }
    const std::string& label() const { return label_; }
    ScopeTable* parent() const { return parentScope_; }
    const NodeList<ScopeTable*>& childScopes() const { return childScopes_; }
    const NodeList<std::string>& insertionOrder() const { return insertionOrder_; }
    size_t symbolCount() const { return symbolCount_; }
    int frameSize() const { return nextByteOffset_; }
    bool isFunctionScope() const { return isFunctionScope_; }
};

// ============================================================================
// SymbolTable — Manages the Hierarchy of Nested ScopeTable Nodes & .symtab Emitter
// ============================================================================
class SymbolTable {
private:
    ScopeTable*           globalScope_;
    ScopeTable*           currentScope_;
    ScopeTable*           currentFunctionScope_;
    NodeList<ScopeTable*> allScopes_; // Owns all allocated ScopeTable instances in creation order
    int                   nextScopeId_;

public:
    SymbolTable();
    ~SymbolTable();

    SymbolTable(const SymbolTable&) = delete;
    SymbolTable& operator=(const SymbolTable&) = delete;

    // Enter a new child scope of currentScope_
    ScopeTable* enterScope(const std::string& label, bool isFunctionScope = false);

    // Exit currentScope_ and return to its parentScope_
    void exitScope();

    // Insert symbol into currentScope_
    bool insert(const SymbolEntry& entry);

    // Lookup in currentScope_ only (for redeclaration checks)
    SymbolEntry* lookupLocal(const std::string& name);

    // Lookup from currentScope_ up to globalScope_
    SymbolEntry* lookup(const std::string& name);

    // Allocate stack frame offset in the enclosing function scope (or current scope)
    int allocateFrameOffset(int byteSize);

    // Compute byte size of primitive or struct types
    int typeSizeInBytes(const std::string& typeName) const;

    // Format the scoped symbol table per Phase 1 Spec Section 4.4 (.symtab)
    std::string formatSymtab(const std::string& rootFileName,
                             const ErrorList& errors) const;

    // Write the formatted symbol table to <outputPath> (.symtab)
    bool writeSymtabFile(const std::string& rootFileName,
                         const std::string& outputPath,
                         ErrorList& errors) const;

    ScopeTable* globalScope() const { return globalScope_; }
    ScopeTable* currentScope() const { return currentScope_; }
    ScopeTable* currentFunctionScope() const { return currentFunctionScope_; }
    int currentScopeId() const { return (currentScope_ != nullptr) ? currentScope_->scopeId() : 0; }
    const NodeList<ScopeTable*>& allScopes() const { return allScopes_; }
};

} // namespace citu

#endif // CITU_SYMBOL_TABLE_HPP

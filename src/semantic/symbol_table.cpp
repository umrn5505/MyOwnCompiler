#include "../../include/semantic/symbol_table.hpp"

namespace citu {

// ============================================================================
// ScopeTable Implementation
// ============================================================================

ScopeTable::ScopeTable(int id,
                       const std::string& label,
                       ScopeTable* parent,
                       bool isFuncScope)
    : scopeId_(id),
      label_(label),
      parentScope_(parent),
      childScopes_(),
      insertionOrder_(),
      symbolCount_(0),
      nextByteOffset_(0),
      isFunctionScope_(isFuncScope) {
    for (size_t i = 0; i < BUCKET_COUNT; ++i) {
        buckets_[i] = nullptr;
    }
}

ScopeTable::~ScopeTable() {
    for (size_t i = 0; i < BUCKET_COUNT; ++i) {
        BucketNode* curr = buckets_[i];
        while (curr != nullptr) {
            BucketNode* next = curr->next;
            delete curr;
            curr = next;
        }
        buckets_[i] = nullptr;
    }
}

bool ScopeTable::insert(const SymbolEntry& entry) {
    if (lookupLocal(entry.name) != nullptr) {
        return false;
    }
    size_t idx = KeywordMap::hashString(entry.name) & (BUCKET_COUNT - 1);
    buckets_[idx] = new BucketNode(entry.name, entry, buckets_[idx]);
    buckets_[idx]->entry.scopeId = scopeId_;
    insertionOrder_.push_back(entry.name);
    ++symbolCount_;
    return true;
}

SymbolEntry* ScopeTable::lookupLocal(const std::string& name) {
    size_t idx = KeywordMap::hashString(name) & (BUCKET_COUNT - 1);
    for (BucketNode* curr = buckets_[idx]; curr != nullptr; curr = curr->next) {
        if (curr->key == name) {
            return &curr->entry;
        }
    }
    return nullptr;
}

const SymbolEntry* ScopeTable::lookupLocal(const std::string& name) const {
    size_t idx = KeywordMap::hashString(name) & (BUCKET_COUNT - 1);
    for (BucketNode* curr = buckets_[idx]; curr != nullptr; curr = curr->next) {
        if (curr->key == name) {
            return &curr->entry;
        }
    }
    return nullptr;
}

SymbolEntry* ScopeTable::lookupChain(const std::string& name) {
    ScopeTable* curr = this;
    while (curr != nullptr) {
        SymbolEntry* found = curr->lookupLocal(name);
        if (found != nullptr) {
            return found;
        }
        curr = curr->parentScope_;
    }
    return nullptr;
}

const SymbolEntry* ScopeTable::lookupChain(const std::string& name) const {
    const ScopeTable* curr = this;
    while (curr != nullptr) {
        const SymbolEntry* found = curr->lookupLocal(name);
        if (found != nullptr) {
            return found;
        }
        curr = curr->parentScope_;
    }
    return nullptr;
}

void ScopeTable::addChildScope(ScopeTable* child) {
    if (child != nullptr) {
        childScopes_.push_back(child);
    }
}

int ScopeTable::allocateOffset(int byteSize) {
    int assigned = nextByteOffset_;
    if (byteSize > 0) {
        nextByteOffset_ += byteSize;
    }
    return assigned;
}

// ============================================================================
// SymbolTable Implementation
// ============================================================================

SymbolTable::SymbolTable()
    : globalScope_(nullptr),
      currentScope_(nullptr),
      currentFunctionScope_(nullptr),
      allScopes_(),
      nextScopeId_(0) {
    globalScope_ = new ScopeTable(nextScopeId_++, "global", nullptr, false);
    allScopes_.push_back(globalScope_);
    currentScope_ = globalScope_;
}

SymbolTable::~SymbolTable() {
    deleteAllNodes(allScopes_);
    globalScope_ = nullptr;
    currentScope_ = nullptr;
    currentFunctionScope_ = nullptr;
}

ScopeTable* SymbolTable::enterScope(const std::string& label, bool isFunctionScope) {
    ScopeTable* child = new ScopeTable(nextScopeId_++, label, currentScope_, isFunctionScope);
    allScopes_.push_back(child);
    if (currentScope_ != nullptr) {
        currentScope_->addChildScope(child);
    }
    currentScope_ = child;
    if (isFunctionScope) {
        currentFunctionScope_ = child;
    }
    return child;
}

void SymbolTable::exitScope() {
    if (currentScope_ != nullptr && currentScope_->parent() != nullptr) {
        if (currentScope_ == currentFunctionScope_) {
            currentFunctionScope_ = nullptr;
        }
        currentScope_ = currentScope_->parent();
    }
}

bool SymbolTable::insert(const SymbolEntry& entry) {
    if (currentScope_ == nullptr) return false;
    return currentScope_->insert(entry);
}

SymbolEntry* SymbolTable::lookupLocal(const std::string& name) {
    if (currentScope_ == nullptr) return nullptr;
    return currentScope_->lookupLocal(name);
}

SymbolEntry* SymbolTable::lookup(const std::string& name) {
    if (currentScope_ == nullptr) return nullptr;
    return currentScope_->lookupChain(name);
}

int SymbolTable::allocateFrameOffset(int byteSize) {
    if (currentFunctionScope_ != nullptr) {
        return currentFunctionScope_->allocateOffset(byteSize);
    }
    if (currentScope_ != nullptr) {
        return currentScope_->allocateOffset(byteSize);
    }
    return 0;
}

int SymbolTable::typeSizeInBytes(const std::string& typeName) const {
    if (typeName == "int" || typeName == "float" || typeName == "string") {
        return 4;
    }
    if (typeName == "char" || typeName == "bool") {
        return 1;
    }
    if (typeName == "void") {
        return 0;
    }
    // Check if typeName is a declared struct in globalScope_
    if (globalScope_ != nullptr) {
        const SymbolEntry* st = globalScope_->lookupLocal(typeName);
        if (st != nullptr && st->category == SymbolCategory::StructType && st->byteSize > 0) {
            return st->byteSize;
        }
    }
    return 4; // default slot size before struct layout or auto inference
}

} // namespace citu

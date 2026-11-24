#include "../../include/semantic/symbol_table.hpp"
#include <fstream>
#include <iomanip>
#include <sstream>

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
    if (globalScope_ != nullptr) {
        const SymbolEntry* st = globalScope_->lookupLocal(typeName);
        if (st != nullptr && st->category == SymbolCategory::StructType && st->byteSize > 0) {
            return st->byteSize;
        }
    }
    return 4;
}

// ============================================================================
// Sub-Phase 4.4: .symtab Intermediate File Emitter (Spec Section 4.4)
// ============================================================================

namespace {

std::string formatDims(const NodeList<int>& dims) {
    if (dims.empty()) return "-";
    std::ostringstream oss;
    for (size_t i = 0; i < dims.size(); ++i) {
        oss << "[" << dims[i] << "]";
    }
    return oss.str();
}

std::string formatLineLoc(const SymbolEntry& e, const std::string& rootFile) {
    if (!e.file.empty() && !rootFile.empty() && e.file != rootFile) {
        return e.file + ":" + std::to_string(e.declarationLine);
    }
    return std::to_string(e.declarationLine);
}

std::string formatOffsetCol(const SymbolEntry& e) {
    if (!e.storageLabel.empty()) {
        return e.storageLabel;
    }
    if (e.memoryOffset >= 0) {
        return std::to_string(e.memoryOffset);
    }
    return "-";
}

struct SymtabRow {
    std::string scopeId;
    std::string parentId;
    std::string name;
    std::string category;
    std::string type;
    std::string dims;
    std::string isConst;
    std::string isStatic;
    std::string line;
    std::string offset;
};

} // namespace

std::string SymbolTable::formatSymtab(const std::string& rootFileName,
                                      const ErrorList& errors) const {
    std::string baseName = rootFileName;
    size_t slash = baseName.find_last_of("/\\");
    if (slash != std::string::npos) {
        baseName = baseName.substr(slash + 1);
    }

    NodeList<SymtabRow> rows;
    size_t wScope  = 7;  // "ScopeID"
    size_t wParent = 6;  // "Parent"
    size_t wName   = 4;  // "Name"
    size_t wCat    = 8;  // "Category"
    size_t wType   = 4;  // "Type"
    size_t wDims   = 10; // "Dimensions"
    size_t wConst  = 5;  // "Const"
    size_t wStatic = 6;  // "Static"
    size_t wLine   = 4;  // "Line"
    size_t wOffset = 6;  // "Offset"

    auto updateWidth = [](size_t& w, const std::string& s) {
        if (s.size() > w) w = s.size();
    };

    for (size_t s = 0; s < allScopes_.size(); ++s) {
        const ScopeTable* scope = allScopes_[s];
        const NodeList<std::string>& order = scope->insertionOrder();
        for (size_t i = 0; i < order.size(); ++i) {
            const SymbolEntry* e = scope->lookupLocal(order[i]);
            if (e == nullptr) continue;

            SymtabRow r;
            r.scopeId  = std::to_string(scope->scopeId());
            r.parentId = (scope->parentScopeId() >= 0)
                             ? std::to_string(scope->parentScopeId())
                             : "-";
            r.name     = e->name;
            r.category = symbolCategoryToString(e->category);
            r.type     = e->dataType;
            r.dims     = formatDims(e->dimensions);
            r.isConst  = e->isConst ? "yes" : "no";
            r.isStatic = e->isStatic ? "yes" : "no";
            r.line     = formatLineLoc(*e, baseName);
            r.offset   = formatOffsetCol(*e);

            updateWidth(wScope,  r.scopeId);
            updateWidth(wParent, r.parentId);
            updateWidth(wName,   r.name);
            updateWidth(wCat,    r.category);
            updateWidth(wType,   r.type);
            updateWidth(wDims,   r.dims);
            updateWidth(wConst,  r.isConst);
            updateWidth(wStatic, r.isStatic);
            updateWidth(wLine,   r.line);
            updateWidth(wOffset, r.offset);

            rows.push_back(r);
        }
    }

    std::ostringstream out;
    out << "# Citu symbol table - " << (baseName.empty() ? "input.citu" : baseName) << "\n";
    out << "# scopes:";
    for (size_t s = 0; s < allScopes_.size(); ++s) {
        const ScopeTable* sc = allScopes_[s];
        if (s > 0) out << ",";
        out << " " << sc->scopeId() << " (" << sc->label();
        if (sc->parentScopeId() >= 0) {
            out << " <- " << sc->parentScopeId();
        }
        out << ")";
    }
    out << "\n#\n";

    // Header row
    out << std::left
        << std::setw(static_cast<int>(wScope))  << "ScopeID"    << " | "
        << std::setw(static_cast<int>(wParent)) << "Parent"     << " | "
        << std::setw(static_cast<int>(wName))   << "Name"       << " | "
        << std::setw(static_cast<int>(wCat))    << "Category"   << " | "
        << std::setw(static_cast<int>(wType))   << "Type"       << " | "
        << std::setw(static_cast<int>(wDims))   << "Dimensions" << " | "
        << std::setw(static_cast<int>(wConst))  << "Const"      << " | "
        << std::setw(static_cast<int>(wStatic)) << "Static"     << " | "
        << std::setw(static_cast<int>(wLine))   << "Line"       << " | "
        << "Offset\n";

    // Divider row
    out << std::string(wScope, '-')  << "-+-"
        << std::string(wParent, '-') << "-+-"
        << std::string(wName, '-')   << "-+-"
        << std::string(wCat, '-')    << "-+-"
        << std::string(wType, '-')   << "-+-"
        << std::string(wDims, '-')   << "-+-"
        << std::string(wConst, '-')  << "-+-"
        << std::string(wStatic, '-') << "-+-"
        << std::string(wLine, '-')   << "-+-"
        << std::string(wOffset, '-') << "\n";

    // Data rows
    for (size_t i = 0; i < rows.size(); ++i) {
        const SymtabRow& r = rows[i];
        out << std::left
            << std::setw(static_cast<int>(wScope))  << r.scopeId  << " | "
            << std::setw(static_cast<int>(wParent)) << r.parentId << " | "
            << std::setw(static_cast<int>(wName))   << r.name     << " | "
            << std::setw(static_cast<int>(wCat))    << r.category << " | "
            << std::setw(static_cast<int>(wType))   << r.type     << " | "
            << std::setw(static_cast<int>(wDims))   << r.dims     << " | "
            << std::setw(static_cast<int>(wConst))  << r.isConst  << " | "
            << std::setw(static_cast<int>(wStatic)) << r.isStatic << " | "
            << std::setw(static_cast<int>(wLine))   << r.line     << " | "
            << r.offset << "\n";
    }

    out << "#\n";
    // Frame size summary for every function scope
    for (size_t s = 0; s < allScopes_.size(); ++s) {
        const ScopeTable* sc = allScopes_[s];
        if (sc->isFunctionScope()) {
            out << "# scope " << sc->scopeId() << " (" << sc->label()
                << ") frame size: " << sc->frameSize() << " bytes\n";
        }
    }

    out << "# " << errors.errorCount() << " errors, "
        << errors.warningCount() << " warning"
        << (errors.warningCount() == 1 ? "" : "s") << "\n";
    for (size_t i = 0; i < errors.size(); ++i) {
        if (errors.at(i).severity == ErrorSeverity::Warning) {
            out << "#   " << errors.at(i).format() << "\n";
        }
    }

    return out.str();
}

bool SymbolTable::writeSymtabFile(const std::string& rootFileName,
                                  const std::string& outputPath,
                                  ErrorList& errors) const {
    std::ofstream out(outputPath);
    if (!out.is_open()) {
        errors.reportSemanticError(outputPath, 1, 1,
                                   "unable to write symbol table file '" + outputPath + "'");
        return false;
    }
    out << formatSymtab(rootFileName, errors);
    return true;
}

} // namespace citu

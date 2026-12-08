#include "../../include/optimizer/data_flow.hpp"
#include "../../include/optimizer/local_optimizer.hpp"

#include <sstream>

namespace citu {

// ============================================================================
// BitVector Implementation
// ============================================================================
BitVector::BitVector(size_t numBits)
    : words_(nullptr),
      numBits_(numBits),
      numWords_((numBits + 63) / 64) {
    if (numWords_ > 0) {
        words_ = new uint64_t[numWords_];
        clearAll();
    }
}

BitVector::BitVector(const BitVector& other)
    : words_(nullptr),
      numBits_(other.numBits_),
      numWords_(other.numWords_) {
    if (numWords_ > 0) {
        words_ = new uint64_t[numWords_];
        for (size_t i = 0; i < numWords_; ++i) {
            words_[i] = other.words_[i];
        }
    }
}

BitVector& BitVector::operator=(const BitVector& other) {
    if (this == &other) return *this;
    delete[] words_;
    words_ = nullptr;
    numBits_ = other.numBits_;
    numWords_ = other.numWords_;
    if (numWords_ > 0) {
        words_ = new uint64_t[numWords_];
        for (size_t i = 0; i < numWords_; ++i) {
            words_[i] = other.words_[i];
        }
    }
    return *this;
}

BitVector::~BitVector() {
    delete[] words_;
    words_ = nullptr;
}

void BitVector::reset(size_t numBits) {
    delete[] words_;
    words_ = nullptr;
    numBits_ = numBits;
    numWords_ = (numBits + 63) / 64;
    if (numWords_ > 0) {
        words_ = new uint64_t[numWords_];
        clearAll();
    }
}

void BitVector::clearAll() {
    for (size_t i = 0; i < numWords_; ++i) {
        words_[i] = 0ULL;
    }
}

void BitVector::setAll() {
    for (size_t i = 0; i < numWords_; ++i) {
        words_[i] = ~0ULL;
    }
    // Mask off unused trailing bits in the final word so count() & equals() stay exact
    size_t rem = numBits_ % 64;
    if (rem != 0 && numWords_ > 0) {
        words_[numWords_ - 1] &= ((1ULL << rem) - 1ULL);
    }
}

void BitVector::set(size_t bit) {
    if (bit >= numBits_) return;
    words_[bit / 64] |= (1ULL << (bit % 64));
}

void BitVector::clear(size_t bit) {
    if (bit >= numBits_) return;
    words_[bit / 64] &= ~(1ULL << (bit % 64));
}

bool BitVector::test(size_t bit) const {
    if (bit >= numBits_) return false;
    return (words_[bit / 64] & (1ULL << (bit % 64))) != 0ULL;
}

bool BitVector::unionWith(const BitVector& other) {
    bool changed = false;
    size_t limit = (numWords_ < other.numWords_) ? numWords_ : other.numWords_;
    for (size_t i = 0; i < limit; ++i) {
        uint64_t updated = words_[i] | other.words_[i];
        if (updated != words_[i]) {
            words_[i] = updated;
            changed = true;
        }
    }
    return changed;
}

bool BitVector::intersectWith(const BitVector& other) {
    bool changed = false;
    size_t limit = (numWords_ < other.numWords_) ? numWords_ : other.numWords_;
    for (size_t i = 0; i < limit; ++i) {
        uint64_t updated = words_[i] & other.words_[i];
        if (updated != words_[i]) {
            words_[i] = updated;
            changed = true;
        }
    }
    return changed;
}

BitVector BitVector::difference(const BitVector& other) const {
    BitVector result(*this);
    size_t limit = (result.numWords_ < other.numWords_) ? result.numWords_ : other.numWords_;
    for (size_t i = 0; i < limit; ++i) {
        result.words_[i] &= ~other.words_[i];
    }
    return result;
}

bool BitVector::equals(const BitVector& other) const {
    if (numBits_ != other.numBits_) return false;
    for (size_t i = 0; i < numWords_; ++i) {
        if (words_[i] != other.words_[i]) return false;
    }
    return true;
}

size_t BitVector::count() const {
    size_t total = 0;
    for (size_t i = 0; i < numWords_; ++i) {
        uint64_t w = words_[i];
        while (w != 0ULL) {
            w &= (w - 1ULL);
            ++total;
        }
    }
    return total;
}

// ============================================================================
// LivenessInfo Implementation
// ============================================================================
int LivenessInfo::getOrAddVar(const std::string& name) {
    if (name.empty() || LocalOptimizer::isAnyLiteral(name)) {
        return -1;
    }
    int existing = findVarId(name);
    if (existing >= 0) return existing;
    int id = static_cast<int>(varNames_.size());
    varNames_.push_back(name);
    return id;
}

int LivenessInfo::findVarId(const std::string& name) const {
    for (size_t i = 0; i < varNames_.size(); ++i) {
        if (varNames_[i] == name) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int LivenessInfo::findBlockIndex(const BasicBlock* blk) const {
    for (size_t i = 0; i < blockData_.size(); ++i) {
        if (blockData_[i].block == blk) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void LivenessInfo::initBlocks(const CFG* cfg) {
    blockData_.clear();
    if (cfg == nullptr) return;
    const NodeList<BasicBlock*>& blocks = cfg->blocks();
    for (size_t i = 0; i < blocks.size(); ++i) {
        blockData_.push_back(BlockLiveness(blocks[i], varNames_.size()));
    }
}

bool LivenessInfo::isLiveIn(const BasicBlock* blk, const std::string& var) const {
    int bIdx = findBlockIndex(blk);
    int vId = findVarId(var);
    if (bIdx < 0 || vId < 0) return false;
    return blockData_[static_cast<size_t>(bIdx)].in.test(static_cast<size_t>(vId));
}

bool LivenessInfo::isLiveOut(const BasicBlock* blk, const std::string& var) const {
    int bIdx = findBlockIndex(blk);
    int vId = findVarId(var);
    if (bIdx < 0 || vId < 0) return false;
    return blockData_[static_cast<size_t>(bIdx)].out.test(static_cast<size_t>(vId));
}

NodeList<std::string> LivenessInfo::liveInNames(const BasicBlock* blk) const {
    NodeList<std::string> names;
    int bIdx = findBlockIndex(blk);
    if (bIdx < 0) return names;
    const BitVector& bv = blockData_[static_cast<size_t>(bIdx)].in;
    for (size_t v = 0; v < varNames_.size(); ++v) {
        if (bv.test(v)) names.push_back(varNames_[v]);
    }
    return names;
}

NodeList<std::string> LivenessInfo::liveOutNames(const BasicBlock* blk) const {
    NodeList<std::string> names;
    int bIdx = findBlockIndex(blk);
    if (bIdx < 0) return names;
    const BitVector& bv = blockData_[static_cast<size_t>(bIdx)].out;
    for (size_t v = 0; v < varNames_.size(); ++v) {
        if (bv.test(v)) names.push_back(varNames_[v]);
    }
    return names;
}

std::string LivenessInfo::format() const {
    std::ostringstream out;
    auto fmtSet = [&](const BitVector& bv) -> std::string {
        std::ostringstream s;
        s << "{";
        bool first = true;
        for (size_t v = 0; v < varNames_.size(); ++v) {
            if (bv.test(v)) {
                if (!first) s << ", ";
                s << varNames_[v];
                first = false;
            }
        }
        s << "}";
        return s.str();
    };

    for (size_t i = 0; i < blockData_.size(); ++i) {
        const BlockLiveness& bl = blockData_[i];
        out << bl.block->label()
            << " | USE=" << fmtSet(bl.use)
            << " | DEF=" << fmtSet(bl.def)
            << " | IN=" << fmtSet(bl.in)
            << " | OUT=" << fmtSet(bl.out) << "\n";
    }
    return out.str();
}

// ============================================================================
// DataFlowAnalyzer Implementation
// ============================================================================
void DataFlowAnalyzer::getInstructionUseDef(const Quadruple& q,
                                            NodeList<std::string>& outUses,
                                            std::string& outDef) {
    outUses.clear();
    outDef.clear();

    auto addUse = [&](const std::string& opnd) {
        if (opnd.empty() || LocalOptimizer::isAnyLiteral(opnd)) return;
        for (size_t i = 0; i < outUses.size(); ++i) {
            if (outUses[i] == opnd) return;
        }
        outUses.push_back(opnd);
    };

    const std::string& op = q.op;
    if (op == "GOTO") {
        return;
    }
    if (op == "IF_FALSE_GOTO" || op == "IF_TRUE_GOTO" ||
        op == "PARAM" || op == "RETURN") {
        addUse(q.arg1);
        return;
    }
    if (op == "CALL") {
        if (!q.result.empty() && !LocalOptimizer::isAnyLiteral(q.result)) {
            outDef = q.result;
        }
        return;
    }
    if (op == "[]=") {
        // result[arg1] = arg2: reads byte offset (arg1) and value (arg2); writes memory
        addUse(q.arg1);
        addUse(q.arg2);
        return;
    }
    if (op == "=[]") {
        // result = arg1[arg2]: reads byte offset (arg2); defines result
        addUse(q.arg2);
        if (!q.result.empty() && !LocalOptimizer::isAnyLiteral(q.result)) {
            outDef = q.result;
        }
        return;
    }
    if (op == "=" || op == "neg" || op == "not") {
        addUse(q.arg1);
        if (!q.result.empty() && !LocalOptimizer::isAnyLiteral(q.result)) {
            outDef = q.result;
        }
        return;
    }

    // Standard binary operation: result = arg1 op arg2
    addUse(q.arg1);
    addUse(q.arg2);
    if (!q.result.empty() && !LocalOptimizer::isAnyLiteral(q.result)) {
        outDef = q.result;
    }
}

LivenessInfo DataFlowAnalyzer::analyzeLiveness(const CFG* cfg) {
    LivenessInfo info;
    if (cfg == nullptr) return info;

    const NodeList<BasicBlock*>& blocks = cfg->blocks();

    // 1. Register persistent (static) variables and all operands referenced in CFG
    const NodeList<std::string>& persistent = cfg->persistentVars();
    for (size_t i = 0; i < persistent.size(); ++i) {
        info.getOrAddVar(persistent[i]);
    }

    NodeList<std::string> uses;
    std::string def;
    for (size_t b = 0; b < blocks.size(); ++b) {
        const NodeList<Quadruple>& insns = blocks[b]->instructions();
        for (size_t i = 0; i < insns.size(); ++i) {
            getInstructionUseDef(insns[i], uses, def);
            for (size_t u = 0; u < uses.size(); ++u) {
                info.getOrAddVar(uses[u]);
            }
            if (!def.empty()) {
                info.getOrAddVar(def);
            }
        }
    }

    // 2. Initialize per-block BitVectors and compute USE[B] / DEF[B]
    info.initBlocks(cfg);

    for (size_t b = 0; b < blocks.size(); ++b) {
        BlockLiveness& bl = info.block(b);
        const NodeList<Quadruple>& insns = blocks[b]->instructions();
        for (size_t i = 0; i < insns.size(); ++i) {
            getInstructionUseDef(insns[i], uses, def);
            // A variable is in USE[B] if read before any write in B
            for (size_t u = 0; u < uses.size(); ++u) {
                int vId = info.findVarId(uses[u]);
                if (vId >= 0 && !bl.def.test(static_cast<size_t>(vId))) {
                    bl.use.set(static_cast<size_t>(vId));
                }
            }
            if (!def.empty()) {
                int dId = info.findVarId(def);
                if (dId >= 0) {
                    bl.def.set(static_cast<size_t>(dId));
                }
            }
        }
    }

    // Build persistent variable mask (live on function exit for static locals)
    BitVector persistentMask(info.varCount());
    for (size_t i = 0; i < persistent.size(); ++i) {
        int pId = info.findVarId(persistent[i]);
        if (pId >= 0) {
            persistentMask.set(static_cast<size_t>(pId));
        }
    }

    // 3. Backward iterative fixed-point data-flow solver
    //    OUT[B] = U_{S in succ(B)} IN[S]  (seeded with persistentMask on exit blocks)
    //    IN[B]  = USE[B] U (OUT[B] \ DEF[B])
    int iterations = 0;
    bool changed = true;
    while (changed && iterations < 128) {
        changed = false;
        ++iterations;

        // Traverse blocks in reverse order for faster convergence
        for (size_t rev = blocks.size(); rev > 0; --rev) {
            size_t b = rev - 1;
            const BasicBlock* blk = blocks[b];
            BlockLiveness& bl = info.block(b);

            BitVector newOut(info.varCount());
            const NodeList<BasicBlock*>& succs = blk->successors();
            if (succs.empty() || blk == cfg->exitBlock()) {
                newOut.unionWith(persistentMask);
            }
            for (size_t s = 0; s < succs.size(); ++s) {
                int sIdx = info.findBlockIndex(succs[s]);
                if (sIdx >= 0) {
                    newOut.unionWith(info.block(static_cast<size_t>(sIdx)).in);
                }
            }

            BitVector liveThrough = newOut.difference(bl.def);
            BitVector newIn(bl.use);
            newIn.unionWith(liveThrough);

            if (!newOut.equals(bl.out) || !newIn.equals(bl.in)) {
                bl.out = newOut;
                bl.in = newIn;
                changed = true;
            }
        }
    }

    info.setIterations(iterations);
    return info;
}

// ============================================================================
// DominatorInfo & Dominator Fixed-Point Analysis
//   DOM[entry] = {entry}
//   DOM[b]     = {b} U (Intersection_{p in pred(b)} DOM[p])
// ============================================================================
void DominatorInfo::init(const CFG* cfg) {
    blocks_.clear();
    dom_.clear();
    if (cfg == nullptr) return;
    const NodeList<BasicBlock*>& cfgBlocks = cfg->blocks();
    for (size_t i = 0; i < cfgBlocks.size(); ++i) {
        blocks_.push_back(cfgBlocks[i]);
        dom_.push_back(BitVector(cfgBlocks.size()));
    }
}

int DominatorInfo::findBlockIndex(const BasicBlock* blk) const {
    for (size_t i = 0; i < blocks_.size(); ++i) {
        if (blocks_[i] == blk) return static_cast<int>(i);
    }
    return -1;
}

bool DominatorInfo::dominates(const BasicBlock* a, const BasicBlock* b) const {
    int aIdx = findBlockIndex(a);
    int bIdx = findBlockIndex(b);
    if (aIdx < 0 || bIdx < 0) return false;
    return dom_[static_cast<size_t>(bIdx)].test(static_cast<size_t>(aIdx));
}

DominatorInfo DataFlowAnalyzer::computeDominators(const CFG* cfg) {
    DominatorInfo info;
    if (cfg == nullptr || cfg->blockCount() == 0) return info;

    info.init(cfg);
    const NodeList<BasicBlock*>& blocks = cfg->blocks();
    int entryIdx = info.findBlockIndex(cfg->entryBlock());
    if (entryIdx < 0) entryIdx = 0;

    for (size_t i = 0; i < blocks.size(); ++i) {
        if (static_cast<int>(i) == entryIdx) {
            info.domSet(i).clearAll();
            info.domSet(i).set(i);
        } else {
            info.domSet(i).setAll();
        }
    }

    bool changed = true;
    int iter = 0;
    while (changed && iter < 128) {
        changed = false;
        ++iter;
        for (size_t i = 0; i < blocks.size(); ++i) {
            if (static_cast<int>(i) == entryIdx) continue;
            const NodeList<BasicBlock*>& preds = blocks[i]->predecessors();
            if (preds.empty()) {
                BitVector onlySelf(blocks.size());
                onlySelf.set(i);
                if (!onlySelf.equals(info.domSet(i))) {
                    info.domSet(i) = onlySelf;
                    changed = true;
                }
                continue;
            }

            BitVector newDom(blocks.size());
            newDom.setAll();
            for (size_t p = 0; p < preds.size(); ++p) {
                int pIdx = info.findBlockIndex(preds[p]);
                if (pIdx >= 0) {
                    newDom.intersectWith(info.domSet(static_cast<size_t>(pIdx)));
                }
            }
            newDom.set(i);
            if (!newDom.equals(info.domSet(i))) {
                info.domSet(i) = newDom;
                changed = true;
            }
        }
    }

    return info;
}

// ============================================================================
// Natural Loop Detection (Back-Edges latch -> header where header dom latch)
// ============================================================================
NodeList<NaturalLoop> DataFlowAnalyzer::findNaturalLoops(const CFG* cfg) {
    NodeList<NaturalLoop> loops;
    if (cfg == nullptr || cfg->blockCount() == 0) return loops;

    DominatorInfo dom = computeDominators(cfg);
    const NodeList<BasicBlock*>& blocks = cfg->blocks();

    auto findOrAddLoop = [&](BasicBlock* header) -> size_t {
        for (size_t i = 0; i < loops.size(); ++i) {
            if (loops[i].header == header) return i;
        }
        NaturalLoop nl;
        nl.header = header;
        nl.body.push_back(header);
        loops.push_back(nl);
        return loops.size() - 1;
    };

    for (size_t b = 0; b < blocks.size(); ++b) {
        BasicBlock* latch = blocks[b];
        const NodeList<BasicBlock*>& succs = latch->successors();
        for (size_t s = 0; s < succs.size(); ++s) {
            BasicBlock* header = succs[s];
            if (header == nullptr || !dom.dominates(header, latch)) {
                continue;
            }

            // Found back-edge latch -> header
            size_t loopIdx = findOrAddLoop(header);
            NaturalLoop& loop = loops[loopIdx];

            bool latchRecorded = false;
            for (size_t l = 0; l < loop.latches.size(); ++l) {
                if (loop.latches[l] == latch) latchRecorded = true;
            }
            if (!latchRecorded) {
                loop.latches.push_back(latch);
            }

            // Reverse-BFS from latch through predecessors stopping at header
            NodeList<BasicBlock*> worklist;
            if (!loop.contains(latch)) {
                loop.body.push_back(latch);
                worklist.push_back(latch);
            }
            size_t head = 0;
            while (head < worklist.size()) {
                BasicBlock* curr = worklist[head++];
                const NodeList<BasicBlock*>& preds = curr->predecessors();
                for (size_t p = 0; p < preds.size(); ++p) {
                    BasicBlock* pred = preds[p];
                    if (pred != nullptr && !loop.contains(pred)) {
                        loop.body.push_back(pred);
                        worklist.push_back(pred);
                    }
                }
            }
        }
    }

    // Sort innermost (smallest body) to outermost (insertion sort on NodeList)
    for (size_t i = 1; i < loops.size(); ++i) {
        NaturalLoop key = loops[i];
        size_t j = i;
        while (j > 0 && loops[j - 1].body.size() > key.body.size()) {
            loops[j] = loops[j - 1];
            --j;
        }
        loops[j] = key;
    }

    return loops;
}

} // namespace citu

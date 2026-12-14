#include "../../include/ai_opt/ai_optimizer.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace citu {

namespace {

std::string trimSpaces(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

int countIOCalls(const IRProgram& prog) {
    int count = 0;
    const NodeList<CFG*>& funcs = prog.functions();
    for (size_t f = 0; f < funcs.size(); ++f) {
        const NodeList<BasicBlock*>& blocks = funcs[f]->blocks();
        for (size_t b = 0; b < blocks.size(); ++b) {
            const NodeList<Quadruple>& ins = blocks[b]->instructions();
            for (size_t i = 0; i < ins.size(); ++i) {
                if (ins[i].op == "CALL" &&
                    (ins[i].arg1.find("__citu_print_") == 0 ||
                     ins[i].arg1.find("__citu_input_") == 0 ||
                     ins[i].arg1 == "printLine" ||
                     ins[i].arg1 == "printDivider")) {
                    ++count;
                }
            }
        }
    }
    return count;
}

} // namespace

// ============================================================================
// JSON Escaping & Lightweight Field Extraction (Zero External Dependencies)
// ============================================================================
std::string AIOptimizer::jsonEscape(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 32);
    for (size_t i = 0; i < raw.size(); ++i) {
        char c = raw[i];
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (static_cast<unsigned char>(c) >= 0x20) {
                    out += c;
                }
                break;
        }
    }
    return out;
}

bool AIOptimizer::extractJsonStringField(const std::string& json,
                                         const std::string& fieldName,
                                         std::string& outValue) {
    std::string needle = "\"" + fieldName + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        ++pos;
    }
    if (pos >= json.size() || json[pos] != '"') return false;
    ++pos;

    outValue.clear();
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '"') {
            return true;
        }
        if (c == '\\' && pos < json.size()) {
            char esc = json[pos++];
            switch (esc) {
                case 'n':  outValue += '\n'; break;
                case 'r':  outValue += '\r'; break;
                case 't':  outValue += '\t'; break;
                case '"':  outValue += '"';  break;
                case '\\': outValue += '\\'; break;
                case '/':  outValue += '/';  break;
                case 'u': {
                    // Decode \uXXXX (Go's encoding/json in Ollama escapes '<', '>', '&' as \u003c, \u003e, \u0026)
                    if (pos + 4 <= json.size()) {
                        unsigned int code = 0;
                        bool validHex = true;
                        for (int h = 0; h < 4; ++h) {
                            char hc = json[pos + h];
                            code <<= 4;
                            if (hc >= '0' && hc <= '9') code |= static_cast<unsigned int>(hc - '0');
                            else if (hc >= 'a' && hc <= 'f') code |= static_cast<unsigned int>(hc - 'a' + 10);
                            else if (hc >= 'A' && hc <= 'F') code |= static_cast<unsigned int>(hc - 'A' + 10);
                            else { validHex = false; break; }
                        }
                        if (validHex) {
                            pos += 4;
                            if (code < 0x80) {
                                outValue += static_cast<char>(code);
                            }
                            break;
                        }
                    }
                    outValue += 'u';
                    break;
                }
                default:   outValue += esc;  break;
            }
        } else {
            outValue += c;
        }
    }
    return false;
}

std::string AIOptimizer::buildOptimizationPrompt(const std::string& irText) {
    std::ostringstream p;
    p << "You are a compiler middle-end IR optimizer for the Citu language.\n"
      << "Your job is to optimize wasteful algorithmic logic in the CFG Three-Address Code (TAC) below.\n\n"
      << "Optimization Rules:\n"
      << "1. REMOVE side-effect-free delay/spin loops whose computed variables are never used by any\n"
      << "   print/input/CALL or RETURN instruction.\n"
      << "2. REPLACE constant-iteration accumulation loops (e.g., adding 1 for i = 0..N-1) with their\n"
      << "   exact closed-form constant result (e.g., sum = N).\n"
      << "3. Strictly preserve EVERY function signature, return value, and ALL observable I/O calls\n"
      << "   (__citu_print_*, __citu_input_*, printLine, printDivider) in the exact same order.\n"
      << "4. Output ONLY '# RATIONALE: <one sentence>' followed by the optimized CFG in the EXACT\n"
      << "   input syntax (FUNCTION / BLOCK B0 (ENTRY): / Preds: [...] | Succs: [...] / TAC lines).\n"
      << "   Do NOT add extra prose outside '# RATIONALE:'. Only output NO_CHANGE if every loop\n"
      << "   performs real I/O or non-trivial work that cannot be simplified.\n\n"
      << "Example Input:\n"
      << "FUNCTION main() -> int:\n"
      << "  BLOCK B0 (ENTRY):\n"
      << "    Preds: [] | Succs: [B1]\n"
      << "    dummy = 0\n"
      << "    k = 0\n"
      << "    GOTO B1\n"
      << "  BLOCK B1:\n"
      << "    Preds: [B0, B3] | Succs: [B2, B4]\n"
      << "    t0 = k < 1000\n"
      << "    IF_FALSE t0 GOTO B4\n"
      << "  BLOCK B2:\n"
      << "    Preds: [B1] | Succs: [B3]\n"
      << "    t1 = dummy + 1\n"
      << "    dummy = t1\n"
      << "    GOTO B3\n"
      << "  BLOCK B3:\n"
      << "    Preds: [B2] | Succs: [B1]\n"
      << "    t2 = k + 1\n"
      << "    k = t2\n"
      << "    GOTO B1\n"
      << "  BLOCK B4:\n"
      << "    Preds: [B1] | Succs: [B5]\n"
      << "    PARAM 7\n"
      << "    CALL __citu_print_int, 1\n"
      << "    RETURN 0\n"
      << "  BLOCK B5 (EXIT):\n"
      << "    Preds: [B4] | Succs: []\n"
      << "    (empty)\n\n"
      << "Example Output:\n"
      << "# RATIONALE: Removed dead 1000-iteration spin loop because 'dummy' is never used.\n"
      << "FUNCTION main() -> int:\n"
      << "  BLOCK B0 (ENTRY):\n"
      << "    Preds: [] | Succs: [B1]\n"
      << "    PARAM 7\n"
      << "    CALL __citu_print_int, 1\n"
      << "    RETURN 0\n"
      << "  BLOCK B1 (EXIT):\n"
      << "    Preds: [B0] | Succs: []\n"
      << "    (empty)\n\n"
      << "Now optimize this INPUT IR:\n"
      << irText << "\n";
    return p.str();
}

bool AIOptimizer::queryOllamaLocal(const std::string& modelName,
                                   const std::string& prompt,
                                   std::string& outResponse,
                                   std::string& outErr) {
    const std::string reqPath = "/tmp/cituc_ai_req.json";
    {
        std::ofstream reqFile(reqPath);
        if (!reqFile.is_open()) {
            outErr = "unable to create temporary AI request payload";
            return false;
        }
        reqFile << "{\"model\":\"" << jsonEscape(modelName)
                << "\",\"prompt\":\"" << jsonEscape(prompt)
                << "\",\"stream\":false,\"options\":{\"temperature\":0.0}}";
    }

    const char* envHost = std::getenv("OLLAMA_HOST");
    std::string baseUrl = (envHost != nullptr && envHost[0] != '\0')
                              ? std::string(envHost)
                              : std::string("http://127.0.0.1:11434");
    std::string cmd = "curl -sS --connect-timeout 2 --max-time 45 -X POST "
                      "'" + baseUrl + "/api/generate' "
                      "-H 'Content-Type: application/json' "
                      "--data-binary @" + reqPath + " 2>&1";

    FILE* pipe = popen(cmd.c_str(), "r");
    if (pipe == nullptr) {
        std::remove(reqPath.c_str());
        outErr = "failed to invoke curl for local Ollama API";
        return false;
    }
    std::string rawJson;
    char buf[512];
    while (std::fgets(buf, sizeof(buf), pipe) != nullptr) {
        rawJson += buf;
    }
    int status = pclose(pipe);
    std::remove(reqPath.c_str());

    if (status != 0 || rawJson.empty()) {
        outErr = "local Ollama server unreachable at " + baseUrl;
        return false;
    }

    std::string apiErr;
    if (extractJsonStringField(rawJson, "error", apiErr)) {
        outErr = "Ollama API error: " + apiErr;
        return false;
    }

    if (!extractJsonStringField(rawJson, "response", outResponse)) {
        outErr = "unexpected response format from local Ollama API";
        return false;
    }
    return true;
}

// ============================================================================
// TAC Line Parser & Candidate CFG Builder / Validator
// ============================================================================
bool AIOptimizer::parseQuadrupleLine(const std::string& rawLine, Quadruple& outQuad) {
    std::string line = trimSpaces(rawLine);
    if (line.empty() || line == "(empty)") return false;

    // 1. GOTO B3
    if (line.find("GOTO ") == 0) {
        std::string target = trimSpaces(line.substr(5));
        if (target.empty()) return false;
        outQuad = Quadruple("GOTO", "", "", target);
        return true;
    }

    // 2. IF_FALSE <cond> GOTO <B>  /  IF_TRUE <cond> GOTO <B>
    if (line.find("IF_FALSE ") == 0 || line.find("IF_TRUE ") == 0) {
        bool isFalse = (line.find("IF_FALSE ") == 0);
        size_t start = isFalse ? 9 : 8;
        size_t gotoPos = line.find(" GOTO ", start);
        if (gotoPos == std::string::npos) return false;
        std::string cond = trimSpaces(line.substr(start, gotoPos - start));
        std::string target = trimSpaces(line.substr(gotoPos + 6));
        if (cond.empty() || target.empty()) return false;
        outQuad = Quadruple(isFalse ? "IF_FALSE_GOTO" : "IF_TRUE_GOTO", cond, "", target);
        return true;
    }

    // 3. PARAM <arg>
    if (line.find("PARAM ") == 0) {
        std::string arg = trimSpaces(line.substr(6));
        if (arg.empty()) return false;
        outQuad = Quadruple("PARAM", arg, "", "");
        return true;
    }

    // 4. RETURN [val]
    if (line == "RETURN") {
        outQuad = Quadruple("RETURN", "", "", "");
        return true;
    }
    if (line.find("RETURN ") == 0) {
        std::string val = trimSpaces(line.substr(7));
        outQuad = Quadruple("RETURN", val, "", "");
        return true;
    }

    // 5. Void CALL: CALL <name>, <argc>
    if (line.find("CALL ") == 0) {
        size_t comma = line.find(',', 5);
        if (comma == std::string::npos) return false;
        std::string fn = trimSpaces(line.substr(5, comma - 5));
        std::string argcStr = trimSpaces(line.substr(comma + 1));
        if (fn.empty() || argcStr.empty()) return false;
        outQuad = Quadruple("CALL", fn, argcStr, "");
        return true;
    }

    // 6. Assignments containing " = "
    size_t eqPos = line.find(" = ");
    if (eqPos == std::string::npos) return false;
    std::string lhs = trimSpaces(line.substr(0, eqPos));
    std::string rhs = trimSpaces(line.substr(eqPos + 3));
    if (lhs.empty() || rhs.empty()) return false;

    // 6a. Indexed store: base[offset] = val
    size_t lbr = lhs.find('[');
    size_t rbr = lhs.rfind(']');
    if (lbr != std::string::npos && rbr != std::string::npos && rbr > lbr) {
        std::string base = trimSpaces(lhs.substr(0, lbr));
        std::string off = trimSpaces(lhs.substr(lbr + 1, rbr - lbr - 1));
        if (base.empty() || off.empty()) return false;
        outQuad = Quadruple("[]=", off, rhs, base);
        return true;
    }

    // 6b. Non-void CALL: dst = CALL fn, argc
    if (rhs.find("CALL ") == 0) {
        size_t comma = rhs.find(',', 5);
        if (comma == std::string::npos) return false;
        std::string fn = trimSpaces(rhs.substr(5, comma - 5));
        std::string argcStr = trimSpaces(rhs.substr(comma + 1));
        if (fn.empty() || argcStr.empty()) return false;
        outQuad = Quadruple("CALL", fn, argcStr, lhs);
        return true;
    }

    // 6c. Unary neg / not: dst = - arg  or  dst = not arg
    if (rhs.find("- ") == 0) {
        outQuad = Quadruple("neg", trimSpaces(rhs.substr(2)), "", lhs);
        return true;
    }
    if (rhs.find("not ") == 0) {
        outQuad = Quadruple("not", trimSpaces(rhs.substr(4)), "", lhs);
        return true;
    }

    // 6d. Indexed load: dst = base[offset]
    if (rhs.front() != '"' && rhs.front() != '\'') {
        size_t rlbr = rhs.find('[');
        size_t rrbr = rhs.rfind(']');
        if (rlbr != std::string::npos && rrbr != std::string::npos && rrbr > rlbr) {
            std::string base = trimSpaces(rhs.substr(0, rlbr));
            std::string off = trimSpaces(rhs.substr(rlbr + 1, rrbr - rlbr - 1));
            if (!base.empty() && !off.empty()) {
                outQuad = Quadruple("=[]", base, off, lhs);
                return true;
            }
        }
    }

    // 6e. Binary operator: dst = arg1 op arg2
    static const char* kBinOps[11] = {
        " == ", " != ", " <= ", " >= ", " < ", " > ",
        " + ", " - ", " * ", " / ", " % "
    };
    if (rhs.front() != '"' && rhs.front() != '\'') {
        for (int k = 0; k < 11; ++k) {
            std::string opSp = kBinOps[k];
            size_t opPos = rhs.find(opSp);
            if (opPos != std::string::npos) {
                std::string a1 = trimSpaces(rhs.substr(0, opPos));
                std::string a2 = trimSpaces(rhs.substr(opPos + opSp.size()));
                std::string op = trimSpaces(opSp);
                if (!a1.empty() && !a2.empty()) {
                    outQuad = Quadruple(op, a1, a2, lhs);
                    return true;
                }
            }
        }
    }

    // 6f. Plain copy assignment: dst = src
    outQuad = Quadruple("=", rhs, "", lhs);
    return true;
}

bool AIOptimizer::parseCandidateIR(const std::string& llmOutput,
                                   const IRProgram& baseline,
                                   IRProgram& outCandidate,
                                   std::string& outRationale,
                                   std::string& outReason) {
    // Strip optional <think>...</think> reasoning blocks (e.g. from qwen3 models)
    std::string cleaned = llmOutput;
    while (true) {
        size_t openPos = cleaned.find("<think>");
        if (openPos == std::string::npos) break;
        size_t closePos = cleaned.find("</think>", openPos + 7);
        if (closePos == std::string::npos) {
            cleaned.erase(openPos);
            break;
        }
        cleaned.erase(openPos, (closePos + 8) - openPos);
    }

    if (cleaned.find("NO_CHANGE") != std::string::npos &&
        cleaned.find("FUNCTION ") == std::string::npos) {
        outReason = "model reported NO_CHANGE";
        return false;
    }

    struct PendingEdge {
        CFG*        cfg;
        BasicBlock* from;
        std::string toLabel;
        PendingEdge() : cfg(nullptr), from(nullptr), toLabel("") {}
        PendingEdge(CFG* c, BasicBlock* f, const std::string& t)
            : cfg(c), from(f), toLabel(t) {}
    };

    struct LabelAlias {
        CFG*        cfg;
        std::string origLabel;
        BasicBlock* blk;
        LabelAlias() : cfg(nullptr), origLabel(""), blk(nullptr) {}
        LabelAlias(CFG* c, const std::string& l, BasicBlock* b)
            : cfg(c), origLabel(l), blk(b) {}
    };

    NodeList<PendingEdge> pendingEdges;
    NodeList<LabelAlias>  labelAliases;

    auto resolveAlias = [&](const CFG* cfg, const std::string& origLbl) -> BasicBlock* {
        for (size_t i = 0; i < labelAliases.size(); ++i) {
            if (labelAliases[i].cfg == cfg && labelAliases[i].origLabel == origLbl) {
                return labelAliases[i].blk;
            }
        }
        return nullptr;
    };

    std::istringstream iss(cleaned);
    std::string rawLine;
    CFG* currentCFG = nullptr;
    BasicBlock* currentBlock = nullptr;
    bool firstBlockInFunc = true;

    while (std::getline(iss, rawLine)) {
        std::string line = trimSpaces(rawLine);
        if (line.empty()) continue;
        if (line.find("```") == 0) continue; // Ignore markdown code fences

        if (line.find("# RATIONALE:") == 0) {
            outRationale = trimSpaces(line.substr(12));
            continue;
        }
        if (line[0] == '#') continue;

        // FUNCTION name(p1, p2) -> retType:
        if (line.find("FUNCTION ") == 0) {
            size_t lp = line.find('(');
            size_t rp = line.find(')');
            size_t arrow = line.find("->");
            size_t colon = line.rfind(':');
            if (lp == std::string::npos || rp == std::string::npos ||
                arrow == std::string::npos || colon == std::string::npos ||
                !(lp < rp && rp < arrow && arrow < colon)) {
                outReason = "malformed FUNCTION header in AI IR";
                return false;
            }
            std::string fnName = trimSpaces(line.substr(9, lp - 9));
            std::string paramsStr = trimSpaces(line.substr(lp + 1, rp - lp - 1));
            std::string retType = trimSpaces(line.substr(arrow + 2, colon - (arrow + 2)));
            currentCFG = outCandidate.createFunctionCFG(fnName, retType);

            if (!paramsStr.empty()) {
                std::istringstream ps(paramsStr);
                std::string tok;
                while (std::getline(ps, tok, ',')) {
                    std::string p = trimSpaces(tok);
                    if (!p.empty()) currentCFG->addParamName(p);
                }
            }

            // Copy persistent (static) variable metadata from baseline function
            const CFG* baseCfg = baseline.findFunction(fnName);
            if (baseCfg != nullptr) {
                const NodeList<std::string>& pers = baseCfg->persistentVars();
                for (size_t k = 0; k < pers.size(); ++k) {
                    currentCFG->addPersistentVar(pers[k], baseCfg->getPersistentInitVal(pers[k]));
                }
            }

            currentBlock = nullptr;
            firstBlockInFunc = true;
            continue;
        }

        // BLOCK B0 (ENTRY):
        if (line.find("BLOCK ") == 0) {
            if (currentCFG == nullptr) {
                outReason = "BLOCK found outside FUNCTION";
                return false;
            }
            std::string rest = trimSpaces(line.substr(6));
            size_t sep = 0;
            while (sep < rest.size() && rest[sep] != ' ' && rest[sep] != ':') {
                ++sep;
            }
            std::string origLabel = rest.substr(0, sep);
            if (origLabel.empty()) {
                outReason = "missing block label in AI IR";
                return false;
            }

            if (firstBlockInFunc) {
                currentBlock = currentCFG->entryBlock();
                firstBlockInFunc = false;
            } else {
                currentBlock = currentCFG->createBlock();
            }

            if (rest.find("(EXIT)") != std::string::npos) {
                currentCFG->setExitBlock(currentBlock);
            }
            if (rest.find("(PREHEADER)") != std::string::npos) {
                currentBlock->setPreHeader(true);
            }
            labelAliases.push_back(LabelAlias(currentCFG, origLabel, currentBlock));
            continue;
        }

        // Preds: [...] | Succs: [...]
        if (line.find("Preds:") == 0) {
            if (currentCFG == nullptr || currentBlock == nullptr) continue;
            size_t succPos = line.find("Succs:");
            if (succPos != std::string::npos) {
                size_t lb = line.find('[', succPos);
                size_t rb = line.find(']', succPos);
                if (lb != std::string::npos && rb != std::string::npos && rb > lb + 1) {
                    std::string listStr = line.substr(lb + 1, rb - lb - 1);
                    std::istringstream ls(listStr);
                    std::string tok;
                    while (std::getline(ls, tok, ',')) {
                        std::string lbl = trimSpaces(tok);
                        if (!lbl.empty()) {
                            pendingEdges.push_back(PendingEdge(currentCFG, currentBlock, lbl));
                        }
                    }
                }
            }
            continue;
        }

        if (line == "(empty)") continue;

        if (currentCFG == nullptr) {
            // Skip any leading prose before the first FUNCTION header
            continue;
        }
        if (currentBlock == nullptr) {
            outReason = "instruction outside BLOCK in AI IR";
            return false;
        }

        Quadruple q;
        if (!parseQuadrupleLine(line, q)) {
            if (currentBlock == currentCFG->exitBlock()) {
                // Ignore trailing explanation prose after an (EXIT) block
                continue;
            }
            outReason = "unparseable TAC instruction in AI IR: '" + line + "'";
            return false;
        }
        currentBlock->emit(q);
    }

    if (outCandidate.functionCount() == 0) {
        outReason = "no FUNCTION blocks parsed from AI output";
        return false;
    }

    // Resolve and wire all Succs edges AND rewrite jump target labels to canonical block labels
    for (size_t e = 0; e < pendingEdges.size(); ++e) {
        BasicBlock* target = resolveAlias(pendingEdges[e].cfg, pendingEdges[e].toLabel);
        if (target == nullptr) {
            outReason = "dangling CFG edge target '" + pendingEdges[e].toLabel + "'";
            return false;
        }
        pendingEdges[e].cfg->connect(pendingEdges[e].from, target);
    }

    const NodeList<CFG*>& funcs = outCandidate.functions();
    for (size_t f = 0; f < funcs.size(); ++f) {
        const NodeList<BasicBlock*>& blocks = funcs[f]->blocks();
        for (size_t b = 0; b < blocks.size(); ++b) {
            NodeList<Quadruple>& ins = blocks[b]->instructions();
            for (size_t i = 0; i < ins.size(); ++i) {
                if (ins[i].op == "GOTO" || ins[i].op == "IF_FALSE_GOTO" ||
                    ins[i].op == "IF_TRUE_GOTO") {
                    BasicBlock* tgt = resolveAlias(funcs[f], ins[i].result);
                    if (tgt == nullptr) {
                        outReason = "dangling branch target '" + ins[i].result + "'";
                        return false;
                    }
                    ins[i].result = tgt->label();
                    funcs[f]->connect(blocks[b], tgt);
                }
            }
        }
    }

    return true;
}

bool AIOptimizer::validateCandidateSemantics(const IRProgram& baseline,
                                             const IRProgram& candidate,
                                             std::string& outReason) {
    if (baseline.functionCount() != candidate.functionCount()) {
        outReason = "function count mismatch between baseline and AI IR";
        return false;
    }

    const NodeList<CFG*>& baseFuncs = baseline.functions();
    for (size_t i = 0; i < baseFuncs.size(); ++i) {
        const CFG* bFn = baseFuncs[i];
        const CFG* cFn = candidate.findFunction(bFn->functionName());
        if (cFn == nullptr) {
            outReason = "AI IR dropped function '" + bFn->functionName() + "'";
            return false;
        }
        if (cFn->returnType() != bFn->returnType() ||
            cFn->paramNames().size() != bFn->paramNames().size()) {
            outReason = "AI IR altered signature of function '" + bFn->functionName() + "'";
            return false;
        }
        if (cFn->blockCount() == 0 || cFn->entryBlock() == nullptr) {
            outReason = "AI IR produced empty CFG for '" + bFn->functionName() + "'";
            return false;
        }
    }

    // Preserve observable I/O calls
    if (countIOCalls(candidate) < countIOCalls(baseline)) {
        outReason = "AI IR removed observable print/input runtime call(s)";
        return false;
    }

    return true;
}

void AIOptimizer::replaceProgramContents(IRProgram& dst, IRProgram& src) {
    NodeList<CFG*>& dstFuncs = dst.functions();
    deleteAllNodes(dstFuncs);
    NodeList<CFG*>& srcFuncs = src.functions();
    for (size_t i = 0; i < srcFuncs.size(); ++i) {
        dstFuncs.push_back(srcFuncs[i]);
    }
    srcFuncs.clear(); // Transfer ownership cleanly so ~src does not double-free!
}

void AIOptimizer::countProgramIR(const IRProgram& prog, int& outBlocks, int& outInsns) {
    outBlocks = 0;
    outInsns = 0;
    const NodeList<CFG*>& funcs = prog.functions();
    for (size_t f = 0; f < funcs.size(); ++f) {
        const NodeList<BasicBlock*>& blocks = funcs[f]->blocks();
        outBlocks += static_cast<int>(blocks.size());
        for (size_t b = 0; b < blocks.size(); ++b) {
            outInsns += static_cast<int>(blocks[b]->instructions().size());
        }
    }
}

AIOptMetrics AIOptimizer::optimize(IRProgram& program,
                                   const std::string& modelName,
                                   ErrorList& errors,
                                   bool verbose,
                                   const std::string& overrideResponse) {
    AIOptMetrics metrics;
    metrics.modelName = modelName;
    metrics.aiInvoked = true;
    countProgramIR(program, metrics.irBlocksBefore, metrics.irInsnsBefore);
    metrics.irBlocksAfter = metrics.irBlocksBefore;
    metrics.irInsnsAfter = metrics.irInsnsBefore;

    std::string responseText;
    std::string errMsg;
    bool gotResponse = false;

    if (!overrideResponse.empty()) {
        metrics.backendUsed = "mock-provider";
        responseText = overrideResponse;
        gotResponse = true;
    } else {
        const char* mockFileEnv = std::getenv("CITUC_AI_MOCK_FILE");
        if (mockFileEnv != nullptr && mockFileEnv[0] != '\0') {
            std::ifstream mf(mockFileEnv);
            if (mf.is_open()) {
                std::ostringstream buf;
                buf << mf.rdbuf();
                responseText = buf.str();
                metrics.backendUsed = "mock-provider";
                gotResponse = true;
            }
        }
    }

    if (!gotResponse) {
        std::string irText = program.formatIR();
        std::string prompt = buildOptimizationPrompt(irText);
        if (verbose) {
            std::cout << "[cituc-ai] Sending CFG IR (" << metrics.irInsnsBefore
                      << " quadruples) to local model '" << modelName << "'...\n";
        }
        if (queryOllamaLocal(modelName, prompt, responseText, errMsg)) {
            metrics.backendUsed = "ollama-http";
            gotResponse = true;
        } else {
            metrics.backendUsed = "offline-fallback";
            metrics.fellBackToDeterministic = true;
            metrics.statusNote = errMsg + " — safely fell back to deterministic -O2 IR";
            errors.reportWarning(ErrorPhase::Semantic, "<ai-optimizer>", 1, 1,
                                 "AI optimizer fallback: " + metrics.statusNote);
            return metrics;
        }
    }

    IRProgram candidate;
    std::string reason;
    if (!parseCandidateIR(responseText, program, candidate, metrics.aiRationale, reason)) {
        metrics.fellBackToDeterministic = true;
        metrics.statusNote = "AI output rejected (" + reason + ") — safely fell back to deterministic -O2 IR";
        errors.reportWarning(ErrorPhase::Semantic, "<ai-optimizer>", 1, 1,
                             "AI optimizer fallback: " + metrics.statusNote);
        return metrics;
    }

    if (!validateCandidateSemantics(program, candidate, reason)) {
        metrics.fellBackToDeterministic = true;
        metrics.statusNote = "AI IR failed safety verification (" + reason + ") — safely fell back to deterministic -O2 IR";
        errors.reportWarning(ErrorPhase::Semantic, "<ai-optimizer>", 1, 1,
                             "AI optimizer fallback: " + metrics.statusNote);
        return metrics;
    }

    int candBlocks = 0;
    int candInsns = 0;
    countProgramIR(candidate, candBlocks, candInsns);

    replaceProgramContents(program, candidate);
    metrics.aiAccepted = true;
    metrics.irBlocksAfter = candBlocks;
    metrics.irInsnsAfter = candInsns;
    metrics.statusNote = "AI-optimized CFG verified and accepted";
    if (verbose) {
        std::cout << "[cituc-ai] Accepted AI IR: " << metrics.irInsnsBefore << " -> "
                  << metrics.irInsnsAfter << " quadruples, "
                  << metrics.irBlocksBefore << " -> " << metrics.irBlocksAfter << " blocks.\n";
    }
    return metrics;
}

std::string AIOptimizer::formatReport(const std::string& sourceFile,
                                      const std::string& aiIrPath,
                                      const std::string& aiAsmPath,
                                      const std::string& outputBinaryPath,
                                      const AIOptMetrics& m) {
    std::ostringstream out;
    out << "========================================================================\n";
    out << "  Citu Compiler (cituc) — On-Demand AI Logic Optimizer Report (-ai)\n";
    out << "========================================================================\n";
    out << "Original Source    : " << sourceFile << " (UNMODIFIED / read-only)\n";
    out << "AI Model           : " << m.modelName << "\n";
    out << "Backend            : " << m.backendUsed << "\n";
    out << "Status             : " << m.statusNote << "\n";
    if (!m.aiRationale.empty()) {
        out << "AI Rationale       : " << m.aiRationale << "\n";
    }
    out << "Generated Artifacts:\n";
    out << "  AI IR            : " << aiIrPath << "\n";
    out << "  AI Assembly      : " << aiAsmPath << "\n";
    if (!outputBinaryPath.empty()) {
        out << "  Linked Output    : " << outputBinaryPath << "\n";
    }
    out << "\n";
    out << "[1] Before (-O2 Deterministic) vs After (-ai) Comparison\n";
    out << "------------------------------------------------------------------------\n";
    out << "  Metric                 | Before (-O2) | After (-ai) | Delta\n";
    out << "  -----------------------+--------------+-------------+----------\n";
    auto row = [&](const std::string& label, long long before, long long after) {
        long long delta = after - before;
        std::ostringstream ds;
        if (delta > 0) ds << "+" << delta;
        else ds << delta;
        out << "  " << std::left << std::setw(22) << label << " | "
            << std::right << std::setw(12) << before << " | "
            << std::setw(11) << after << " | "
            << std::setw(8) << ds.str() << "\n";
    };
    row("CFG Basic Blocks", m.irBlocksBefore, m.irBlocksAfter);
    row("IR Quadruples", m.irInsnsBefore, m.irInsnsAfter);
    row("ARM64 Instructions", m.asmInsnsBefore, m.asmInsnsAfter);
    row("__TEXT Code Bytes", m.codeBytesBefore, m.codeBytesAfter);
    if (m.binaryBytesBefore >= 0 && m.binaryBytesAfter >= 0) {
        row("Mach-O Binary Bytes", m.binaryBytesBefore, m.binaryBytesAfter);
    }
    out << "========================================================================\n";
    return out.str();
}

bool AIOptimizer::writeReportFile(const std::string& sourceFile,
                                  const std::string& aiIrPath,
                                  const std::string& aiAsmPath,
                                  const std::string& outputBinaryPath,
                                  const AIOptMetrics& metrics,
                                  const std::string& reportPath,
                                  ErrorList& errors) {
    std::ofstream out(reportPath);
    if (!out.is_open()) {
        errors.reportError(ErrorPhase::Semantic, reportPath, 1, 1,
                           "unable to write AI report '" + reportPath + "'");
        return false;
    }
    out << formatReport(sourceFile, aiIrPath, aiAsmPath, outputBinaryPath, metrics);
    return true;
}

} // namespace citu

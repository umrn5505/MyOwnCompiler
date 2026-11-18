#ifndef CITU_PARSE_TREE_HPP
#define CITU_PARSE_TREE_HPP

#include "../common/error_reporter.hpp"
#include "../common/node_list.hpp"
#include "../common/token.hpp"
#include <string>

namespace citu {

// ============================================================================
// Concrete Syntax Tree (ParseTreeNode)
// Represents the exact EBNF derivation tree including every non-terminal rule
// and every matched terminal token (including punctuation and NEWLINE).
// ============================================================================
struct ParseTreeNode {
    std::string              symbol;     // Non-terminal name (e.g. "Statement") or TokenType name
    bool                     isTerminal; // true for leaf tokens, false for grammar rules
    Token                    token;      // populated when isTerminal == true
    std::string              file;       // source file for location annotation
    int                      line;       // 1-based line number
    int                      column;     // 1-based column number
    std::string              note;       // optional inline annotation
    NodeList<ParseTreeNode*> children;   // owned child nodes in left-to-right order

    // Construct a non-terminal grammar rule node
    explicit ParseTreeNode(const std::string& ruleName,
                           const std::string& srcFile = "",
                           int ln = 0,
                           int col = 0)
        : symbol(ruleName),
          isTerminal(false),
          token(),
          file(srcFile),
          line(ln),
          column(col),
          note(""),
          children() {}

    // Construct a terminal token leaf node
    explicit ParseTreeNode(const Token& tok)
        : symbol(tokenTypeToString(tok.type)),
          isTerminal(true),
          token(tok),
          file(tok.file),
          line(tok.line),
          column(tok.column),
          note(""),
          children() {}

    ~ParseTreeNode() {
        deleteAllNodes(children);
    }

    ParseTreeNode(const ParseTreeNode&) = delete;
    ParseTreeNode& operator=(const ParseTreeNode&) = delete;

    void addChild(ParseTreeNode* child) {
        if (child != nullptr) {
            children.push_back(child);
        }
    }

    void addTerminal(const Token& tok) {
        children.push_back(new ParseTreeNode(tok));
    }

    // Format the concrete parse tree as an indented ASCII derivation dump (.parsetree)
    std::string format(const std::string& rootFileName = "") const;

    // Write the formatted parse tree to <outputPath> (.parsetree)
    static bool writeToFile(const ParseTreeNode* root,
                            const std::string& rootFileName,
                            const std::string& outputPath,
                            ErrorList& errors);
};

} // namespace citu

#endif // CITU_PARSE_TREE_HPP

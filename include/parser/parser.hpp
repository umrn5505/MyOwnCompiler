#ifndef CITU_PARSER_HPP
#define CITU_PARSER_HPP

#include "../common/error_reporter.hpp"
#include "../common/token.hpp"
#include "ast.hpp"
#include "parse_tree.hpp"
#include <string>

namespace citu {

struct ParseResult {
    ParseTreeNode* parseTree;
    ProgramNode*   ast;

    ParseResult() : parseTree(nullptr), ast(nullptr) {}
    ParseResult(ParseTreeNode* pt, ProgramNode* a) : parseTree(pt), ast(a) {}

    ~ParseResult() {
        delete parseTree;
        delete ast;
    }

    ParseResult(const ParseResult&) = delete;
    ParseResult& operator=(const ParseResult&) = delete;

    ParseResult(ParseResult&& other) noexcept
        : parseTree(other.parseTree), ast(other.ast) {
        other.parseTree = nullptr;
        other.ast = nullptr;
    }

    ParseResult& operator=(ParseResult&& other) noexcept {
        if (this != &other) {
            delete parseTree;
            delete ast;
            parseTree = other.parseTree;
            ast = other.ast;
            other.parseTree = nullptr;
            other.ast = nullptr;
        }
        return *this;
    }
};

class Parser {
private:
    TokenStream& stream_;
    ErrorList&   errors_;
    std::string  rootFile_;

    // Cursor helpers delegating to TokenStream
    const Token& peek() const { return stream_.peek(); }
    const Token& peekNext() const { return stream_.peekNext(); }
    const Token& previous() const { return stream_.previous(); }
    bool isAtEnd() const { return stream_.isAtEnd(); }
    bool check(TokenType type) const { return stream_.check(type); }
    const Token& advance() { return stream_.advance(); }
    bool match(TokenType type) { return stream_.match(type); }

    void reportSyntaxError(const Token& tok, const std::string& message);
    void synchronizeToNextLine();

    static bool isPrimitiveTypeToken(TokenType type);
    bool isTypeStart() const;
    bool isVarDeclStart() const;

    // Statement line-termination enforcement (; followed immediately by NEWLINE or EOF)
    bool consumeStmtTerminator(ParseTreeNode* parentPT);
    bool consumeTrailingNewline(ParseTreeNode* parentPT, const std::string& contextMsg);

    // Top-level & Type rules
    bool parseType(ParseTreeNode* parentPT, std::string& outTypeName);
    bool parseReturnType(ParseTreeNode* parentPT, std::string& outReturnType);
    bool parseArrayDimsDecl(ParseTreeNode* parentPT, NodeList<int>& outDims);

    ASTNode* parseTopLevelDecl(ParseTreeNode* declListPT);
    StructDeclNode* parseStructDecl(ParseTreeNode* topDeclPT);
    FunctionDeclNode* parseFunctionDecl(ParseTreeNode* topDeclPT,
                                        ParseTreeNode* returnTypePT,
                                        const std::string& returnType,
                                        const Token& nameTok);
    ParamNode* parseParam(ParseTreeNode* paramListPT);

    // Block & Statement rules
    BlockNode* parseBlock(ParseTreeNode* parentPT, const std::string& contextName);
    ASTNode* parseStatement(ParseTreeNode* stmtListPT);
    ASTNode* parseVarDecl(ParseTreeNode* parentPT, bool allowStatic = true);
    AssignStmtNode* parseAssignStmt(ParseTreeNode* parentPT);
    LValueNode* parseLValue(ParseTreeNode* parentPT);
    FuncCallNode* parseFuncCall(ParseTreeNode* parentPT, bool asStatement);
    IOStmtNode* parseIOStmt(ParseTreeNode* parentPT);
    ReturnStmtNode* parseReturnStmt(ParseTreeNode* parentPT);
    BreakStmtNode* parseBreakStmt(ParseTreeNode* parentPT);
    ContinueStmtNode* parseContinueStmt(ParseTreeNode* parentPT);

    // Compound Control-Flow rules
    IfStmtNode* parseIfStmt(ParseTreeNode* compoundPT);
    WhileStmtNode* parseWhileStmt(ParseTreeNode* compoundPT);
    ForStmtNode* parseForStmt(ParseTreeNode* compoundPT);
    SwitchStmtNode* parseSwitchStmt(ParseTreeNode* compoundPT);

    // Expression Precedence Hierarchy rules
    ExprNode* parseExpr(ParseTreeNode* parentPT);
    ExprNode* parseOrExpr(ParseTreeNode* parentPT);
    ExprNode* parseAndExpr(ParseTreeNode* parentPT);
    ExprNode* parseEqualityExpr(ParseTreeNode* parentPT);
    ExprNode* parseRelationalExpr(ParseTreeNode* parentPT);
    ExprNode* parseAdditiveExpr(ParseTreeNode* parentPT);
    ExprNode* parseMultiplicativeExpr(ParseTreeNode* parentPT);
    ExprNode* parseUnaryExpr(ParseTreeNode* parentPT);
    ExprNode* parsePostfixExpr(ParseTreeNode* parentPT);
    ExprNode* parsePrimaryExpr(ParseTreeNode* parentPT);

public:
    Parser(TokenStream& stream,
           ErrorList& errors,
           const std::string& rootFileName = "");

    ParseResult parse();
};

} // namespace citu

#endif // CITU_PARSER_HPP

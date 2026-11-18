#include "../../include/parser/parser.hpp"
#include <cstdlib>

namespace citu {

Parser::Parser(TokenStream& stream,
               ErrorList& errors,
               const std::string& rootFileName)
    : stream_(stream), errors_(errors), rootFile_(rootFileName) {}

void Parser::reportSyntaxError(const Token& tok, const std::string& message) {
    errors_.reportError(ErrorPhase::Parser,
                        tok.file.empty() ? rootFile_ : tok.file,
                        tok.line,
                        tok.column,
                        message);
}

// Panic-mode error recovery: skips remaining tokens on the faulty line up to NEWLINE or '}'
void Parser::synchronizeToNextLine() {
    size_t startPos = stream_.cursor();
    while (!isAtEnd() &&
           !check(TokenType::TOKEN_NEWLINE) &&
           !check(TokenType::RBRACE)) {
        advance();
    }
    if (check(TokenType::TOKEN_NEWLINE)) {
        advance();
    } else if (!isAtEnd() && stream_.cursor() == startPos) {
        // Guarantee forward progress even if the error occurred directly on '}'
        advance();
    }
}

bool Parser::isPrimitiveTypeToken(TokenType type) {
    return type == TokenType::KW_INT ||
           type == TokenType::KW_FLOAT ||
           type == TokenType::KW_CHAR ||
           type == TokenType::KW_BOOL ||
           type == TokenType::KW_STRING;
}

bool Parser::isTypeStart() const {
    return isPrimitiveTypeToken(peek().type) || peek().type == TokenType::IDENTIFIER;
}

bool Parser::isVarDeclStart() const {
    TokenType t = peek().type;
    if (t == TokenType::KW_STATIC || t == TokenType::KW_CONST || t == TokenType::KW_AUTO) {
        return true;
    }
    if (isPrimitiveTypeToken(t)) {
        return true;
    }
    // LL(2) check: IDENTIFIER followed by IDENTIFIER is a struct variable declaration (e.g. Item laptop;)
    if (t == TokenType::IDENTIFIER && peekNext().type == TokenType::IDENTIFIER) {
        return true;
    }
    return false;
}

// Strictly enforces: every simple statement ends with ';' followed immediately by NEWLINE (or EOF)
bool Parser::consumeStmtTerminator(ParseTreeNode* parentPT) {
    if (!check(TokenType::SEMICOLON)) {
        if (check(TokenType::COMMA)) {
            reportSyntaxError(peek(),
                              "multiple variable declarations or comma-separated expressions on a single line are not allowed in Citu");
        } else {
            reportSyntaxError(peek(),
                              "expected ';' at end of statement before '" + peek().lexeme + "'");
        }
        synchronizeToNextLine();
        return false;
    }

    Token semiTok = advance();
    if (parentPT != nullptr) {
        parentPT->addTerminal(semiTok);
    }

    if (check(TokenType::TOKEN_NEWLINE)) {
        Token nlTok = advance();
        if (parentPT != nullptr) {
            parentPT->addTerminal(nlTok);
        }
        return true;
    }

    if (isAtEnd()) {
        return true;
    }

    // Another token exists on the same line after ';' -> violates One-Statement-Per-Line rule
    reportSyntaxError(peek(),
                      "only one statement is allowed per line in Citu; expected newline after ';' but found '" +
                      peek().lexeme + "'");
    synchronizeToNextLine();
    return false;
}

bool Parser::consumeTrailingNewline(ParseTreeNode* parentPT, const std::string& contextMsg) {
    if (check(TokenType::TOKEN_NEWLINE)) {
        Token nlTok = advance();
        if (parentPT != nullptr) {
            parentPT->addTerminal(nlTok);
        }
        return true;
    }
    if (isAtEnd()) {
        return true;
    }
    reportSyntaxError(peek(),
                      "expected newline after " + contextMsg + ", found '" + peek().lexeme + "'");
    synchronizeToNextLine();
    return false;
}

bool Parser::parseType(ParseTreeNode* parentPT, std::string& outTypeName) {
    ParseTreeNode* typePT = new ParseTreeNode("Type", peek().file, peek().line, peek().column);
    if (isPrimitiveTypeToken(peek().type)) {
        Token tok = advance();
        ParseTreeNode* primPT = new ParseTreeNode("PrimitiveType", tok.file, tok.line, tok.column);
        primPT->addTerminal(tok);
        typePT->addChild(primPT);
        if (parentPT != nullptr) parentPT->addChild(typePT);
        else delete typePT;
        outTypeName = tok.lexeme;
        return true;
    }
    if (check(TokenType::IDENTIFIER)) {
        Token tok = advance();
        typePT->addTerminal(tok);
        if (parentPT != nullptr) parentPT->addChild(typePT);
        else delete typePT;
        outTypeName = tok.lexeme;
        return true;
    }
    delete typePT;
    reportSyntaxError(peek(), "expected data type name, found '" + peek().lexeme + "'");
    return false;
}

bool Parser::parseReturnType(ParseTreeNode* parentPT, std::string& outReturnType) {
    ParseTreeNode* retPT = new ParseTreeNode("ReturnType", peek().file, peek().line, peek().column);
    if (check(TokenType::KW_VOID)) {
        Token tok = advance();
        retPT->addTerminal(tok);
        if (parentPT != nullptr) parentPT->addChild(retPT);
        else delete retPT;
        outReturnType = "void";
        return true;
    }
    if (parseType(retPT, outReturnType)) {
        if (parentPT != nullptr) parentPT->addChild(retPT);
        else delete retPT;
        return true;
    }
    delete retPT;
    return false;
}

// ArrayDimsDecl -> ( "[" INT_LIT "]" )+
bool Parser::parseArrayDimsDecl(ParseTreeNode* parentPT, NodeList<int>& outDims) {
    ParseTreeNode* dimsPT = new ParseTreeNode("ArrayDimsDecl", peek().file, peek().line, peek().column);
    while (check(TokenType::LBRACKET)) {
        Token lbr = advance();
        dimsPT->addTerminal(lbr);

        if (!check(TokenType::INT_LIT)) {
            reportSyntaxError(peek(),
                              "array declaration dimension must be a compile-time integer constant, found '" +
                              peek().lexeme + "'");
            delete dimsPT;
            return false;
        }
        Token dimTok = advance();
        dimsPT->addTerminal(dimTok);
        int dimVal = std::atoi(dimTok.lexeme.c_str());
        if (dimVal <= 0) {
            reportSyntaxError(dimTok, "array dimension size must be greater than 0");
            delete dimsPT;
            return false;
        }
        outDims.push_back(dimVal);

        if (!check(TokenType::RBRACKET)) {
            reportSyntaxError(peek(), "expected ']' after array dimension size");
            delete dimsPT;
            return false;
        }
        dimsPT->addTerminal(advance());
    }

    if (parentPT != nullptr) {
        parentPT->addChild(dimsPT);
    } else {
        delete dimsPT;
    }
    return true;
}

// ============================================================================
// Top-Level Program & Declarations
// ============================================================================

ParseResult Parser::parse() {
    stream_.reset();
    const Token& firstTok = peek();

    ParseTreeNode* rootPT = new ParseTreeNode("Program", rootFile_, firstTok.line, firstTok.column);
    ParseTreeNode* prepListPT = new ParseTreeNode("PreprocessorList", rootFile_, 1, 1);
    prepListPT->note = "(empty: directives handled by the preprocessor)";
    rootPT->addChild(prepListPT);

    ParseTreeNode* declListPT = new ParseTreeNode("DeclList", rootFile_, firstTok.line, firstTok.column);
    rootPT->addChild(declListPT);

    ProgramNode* programAST = new ProgramNode(rootFile_, firstTok.line, firstTok.column);

    while (!isAtEnd()) {
        if (check(TokenType::TOKEN_NEWLINE)) {
            advance();
            continue;
        }
        ASTNode* decl = parseTopLevelDecl(declListPT);
        if (decl != nullptr) {
            programAST->declarations.push_back(decl);
        }
    }

    if (check(TokenType::TOKEN_EOF)) {
        rootPT->addTerminal(peek());
    }

    return ParseResult(rootPT, programAST);
}

ASTNode* Parser::parseTopLevelDecl(ParseTreeNode* declListPT) {
    const Token& startTok = peek();

    if (startTok.type == TokenType::TOKEN_RESERVED) {
        reportSyntaxError(startTok,
                          "'" + startTok.lexeme +
                          "' is an excluded C++ feature and is not supported in Citu");
        synchronizeToNextLine();
        return nullptr;
    }

    ParseTreeNode* topPT = new ParseTreeNode("TopLevelDecl", startTok.file, startTok.line, startTok.column);

    // 1. Struct declaration
    if (check(TokenType::KW_STRUCT)) {
        StructDeclNode* structAST = parseStructDecl(topPT);
        if (structAST != nullptr) {
            declListPT->addChild(topPT);
            return structAST;
        }
        delete topPT;
        return nullptr;
    }

    // 2. Function declaration or definition: ReturnType IDENTIFIER "(" ...
    //    Check if this starts with 'void' or if it's Type IDENTIFIER '('
    if (check(TokenType::KW_VOID) ||
        (isTypeStart() && peekNext().type == TokenType::IDENTIFIER)) {
        size_t savedCursor = stream_.cursor();
        // Check if token at savedCursor + 2 is '('
        const Token& thirdTok = stream_[savedCursor + 2];
        if (check(TokenType::KW_VOID) || thirdTok.type == TokenType::LPAREN) {
            ParseTreeNode* retTypePT = new ParseTreeNode("ReturnTypeWrapper");
            std::string retType;
            if (!parseReturnType(retTypePT, retType)) {
                delete retTypePT;
                delete topPT;
                synchronizeToNextLine();
                return nullptr;
            }
            ParseTreeNode* actualRetPT = retTypePT->children[0];
            retTypePT->children.clear();
            delete retTypePT;

            if (!check(TokenType::IDENTIFIER)) {
                reportSyntaxError(peek(), "expected function name after return type '" + retType + "'");
                delete actualRetPT;
                delete topPT;
                synchronizeToNextLine();
                return nullptr;
            }
            Token nameTok = advance();
            FunctionDeclNode* funcAST = parseFunctionDecl(topPT, actualRetPT, retType, nameTok);
            if (funcAST != nullptr) {
                declListPT->addChild(topPT);
                return funcAST;
            }
            delete topPT;
            return nullptr;
        }
    }

    // 3. Global variable declaration
    if (isVarDeclStart()) {
        ParseTreeNode* globalPT = new ParseTreeNode("GlobalVarDecl", startTok.file, startTok.line, startTok.column);
        ASTNode* varAST = parseVarDecl(globalPT, true);
        if (varAST != nullptr && consumeStmtTerminator(globalPT)) {
            topPT->addChild(globalPT);
            declListPT->addChild(topPT);
            return varAST;
        }
        delete varAST;
        delete globalPT;
        delete topPT;
        return nullptr;
    }

    reportSyntaxError(startTok,
                      "unexpected token '" + startTok.lexeme + "' at top level; expected struct, function, or declaration");
    delete topPT;
    synchronizeToNextLine();
    return nullptr;
}

// StructDecl -> "struct" IDENTIFIER "{" NEWLINE MemberList "}" ";" NEWLINE
StructDeclNode* Parser::parseStructDecl(ParseTreeNode* topDeclPT) {
    Token structTok = advance(); // consume 'struct'
    ParseTreeNode* structPT = new ParseTreeNode("StructDecl", structTok.file, structTok.line, structTok.column);
    structPT->addTerminal(structTok);

    if (!check(TokenType::IDENTIFIER)) {
        reportSyntaxError(peek(), "expected struct name after 'struct'");
        delete structPT;
        synchronizeToNextLine();
        return nullptr;
    }
    Token nameTok = advance();
    structPT->addTerminal(nameTok);

    if (!check(TokenType::LBRACE)) {
        reportSyntaxError(peek(), "expected '{' to open struct '" + nameTok.lexeme + "' body");
        delete structPT;
        synchronizeToNextLine();
        return nullptr;
    }
    structPT->addTerminal(advance()); // '{'

    if (!consumeTrailingNewline(structPT, "struct opening '{'")) {
        delete structPT;
        return nullptr;
    }

    ParseTreeNode* memberListPT = new ParseTreeNode("MemberList", peek().file, peek().line, peek().column);
    StructDeclNode* structAST = new StructDeclNode(nameTok.lexeme, structTok.file, structTok.line, structTok.column);

    while (!isAtEnd() && !check(TokenType::RBRACE)) {
        if (check(TokenType::TOKEN_NEWLINE)) {
            advance();
            continue;
        }

        const Token& memStart = peek();
        ParseTreeNode* memPT = new ParseTreeNode("MemberDecl", memStart.file, memStart.line, memStart.column);
        std::string memType;
        if (!parseType(memPT, memType)) {
            delete memPT;
            synchronizeToNextLine();
            continue;
        }

        if (!check(TokenType::IDENTIFIER)) {
            reportSyntaxError(peek(), "expected struct member name after type '" + memType + "'");
            delete memPT;
            synchronizeToNextLine();
            continue;
        }
        Token memNameTok = advance();
        memPT->addTerminal(memNameTok);

        if (check(TokenType::COMMA)) {
            reportSyntaxError(peek(),
                              "multiple struct member declarations on a single line are not allowed in Citu");
            delete memPT;
            synchronizeToNextLine();
            continue;
        }

        ASTNode* memberAST = nullptr;
        if (check(TokenType::LBRACKET)) {
            ArrayDeclNode* arrMem = new ArrayDeclNode(
                memType, memNameTok.lexeme, false, memStart.file, memStart.line, memStart.column);
            if (!parseArrayDimsDecl(memPT, arrMem->dims)) {
                delete arrMem;
                delete memPT;
                synchronizeToNextLine();
                continue;
            }
            memberAST = arrMem;
        } else {
            memberAST = new VarDeclNode(
                memType, memNameTok.lexeme, nullptr, false, false, false,
                memStart.file, memStart.line, memStart.column);
        }

        if (consumeStmtTerminator(memPT)) {
            memberListPT->addChild(memPT);
            structAST->members.push_back(memberAST);
        } else {
            delete memberAST;
            delete memPT;
        }
    }

    structPT->addChild(memberListPT);

    if (!check(TokenType::RBRACE)) {
        reportSyntaxError(peek(), "unclosed struct '" + nameTok.lexeme + "'; expected '}'");
        delete structAST;
        delete structPT;
        return nullptr;
    }
    structPT->addTerminal(advance()); // '}'

    if (!check(TokenType::SEMICOLON)) {
        reportSyntaxError(peek(), "expected ';' after closing '}' of struct '" + nameTok.lexeme + "'");
        delete structAST;
        delete structPT;
        synchronizeToNextLine();
        return nullptr;
    }

    if (!consumeStmtTerminator(structPT)) {
        delete structAST;
        delete structPT;
        return nullptr;
    }

    topDeclPT->addChild(structPT);
    return structAST;
}

FunctionDeclNode* Parser::parseFunctionDecl(ParseTreeNode* topDeclPT,
                                            ParseTreeNode* returnTypePT,
                                            const std::string& returnType,
                                            const Token& nameTok) {
    ParseTreeNode* funcPT = new ParseTreeNode("FunctionDecl", nameTok.file, nameTok.line, nameTok.column);
    funcPT->addChild(returnTypePT);
    funcPT->addTerminal(nameTok);

    if (!check(TokenType::LPAREN)) {
        reportSyntaxError(peek(), "expected '(' after function name '" + nameTok.lexeme + "'");
        delete funcPT;
        synchronizeToNextLine();
        return nullptr;
    }
    funcPT->addTerminal(advance()); // '('

    FunctionDeclNode* funcAST = new FunctionDeclNode(
        returnType, nameTok.lexeme, false, nameTok.file, nameTok.line, nameTok.column);

    if (!check(TokenType::RPAREN)) {
        ParseTreeNode* paramListPT = new ParseTreeNode("ParamList", peek().file, peek().line, peek().column);
        while (true) {
            ParamNode* param = parseParam(paramListPT);
            if (param == nullptr) {
                delete paramListPT;
                delete funcAST;
                delete funcPT;
                synchronizeToNextLine();
                return nullptr;
            }
            funcAST->params.push_back(param);
            if (check(TokenType::COMMA)) {
                paramListPT->addTerminal(advance());
            } else {
                break;
            }
        }
        funcPT->addChild(paramListPT);
    }

    if (!check(TokenType::RPAREN)) {
        reportSyntaxError(peek(), "expected ')' after function parameters");
        delete funcAST;
        delete funcPT;
        synchronizeToNextLine();
        return nullptr;
    }
    funcPT->addTerminal(advance()); // ')'

    ParseTreeNode* tailPT = new ParseTreeNode("FunctionTail", peek().file, peek().line, peek().column);

    // Function prototype (e.g. void printLine(string text);)
    if (check(TokenType::SEMICOLON)) {
        funcAST->isPrototype = true;
        if (!consumeStmtTerminator(tailPT)) {
            delete tailPT;
            delete funcAST;
            delete funcPT;
            return nullptr;
        }
        funcPT->addChild(tailPT);
        topDeclPT->addChild(funcPT);
        return funcAST;
    }

    // Function definition with mandatory Block { ... }
    BlockNode* body = parseBlock(tailPT, "function '" + nameTok.lexeme + "'");
    if (body == nullptr) {
        delete tailPT;
        delete funcAST;
        delete funcPT;
        return nullptr;
    }
    funcAST->body = body;

    if (!consumeTrailingNewline(tailPT, "closing '}' of function '" + nameTok.lexeme + "'")) {
        delete tailPT;
        delete funcAST;
        delete funcPT;
        return nullptr;
    }

    funcPT->addChild(tailPT);
    topDeclPT->addChild(funcPT);
    return funcAST;
}

ParamNode* Parser::parseParam(ParseTreeNode* paramListPT) {
    const Token& startTok = peek();
    ParseTreeNode* paramPT = new ParseTreeNode("Param", startTok.file, startTok.line, startTok.column);

    bool isConst = false;
    if (check(TokenType::KW_CONST)) {
        isConst = true;
        paramPT->addTerminal(advance());
    }

    std::string typeName;
    if (!parseType(paramPT, typeName)) {
        delete paramPT;
        return nullptr;
    }

    if (!check(TokenType::IDENTIFIER)) {
        reportSyntaxError(peek(), "expected parameter name after type '" + typeName + "'");
        delete paramPT;
        return nullptr;
    }
    Token nameTok = advance();
    paramPT->addTerminal(nameTok);

    ParamNode* paramAST = new ParamNode(
        typeName, nameTok.lexeme, isConst, startTok.file, startTok.line, startTok.column);

    if (check(TokenType::LBRACKET)) {
        if (!parseArrayDimsDecl(paramPT, paramAST->arrayDims)) {
            delete paramAST;
            delete paramPT;
            return nullptr;
        }
    }

    paramListPT->addChild(paramPT);
    return paramAST;
}

// ============================================================================
// Block & Statement Rules
// ============================================================================

BlockNode* Parser::parseBlock(ParseTreeNode* parentPT, const std::string& contextName) {
    if (!check(TokenType::LBRACE)) {
        reportSyntaxError(peek(),
                          "mandatory '{' expected to open block scope for " + contextName +
                          ", found '" + peek().lexeme + "'");
        synchronizeToNextLine();
        return nullptr;
    }

    Token lbraceTok = advance();
    ParseTreeNode* blockPT = new ParseTreeNode("Block", lbraceTok.file, lbraceTok.line, lbraceTok.column);
    blockPT->addTerminal(lbraceTok);

    if (!consumeTrailingNewline(blockPT, "opening '{' of " + contextName)) {
        delete blockPT;
        return nullptr;
    }

    ParseTreeNode* stmtListPT = new ParseTreeNode("StmtList", peek().file, peek().line, peek().column);
    BlockNode* blockAST = new BlockNode(lbraceTok.file, lbraceTok.line, lbraceTok.column);

    while (!isAtEnd() && !check(TokenType::RBRACE)) {
        if (check(TokenType::TOKEN_NEWLINE)) {
            advance();
            continue;
        }
        ASTNode* stmt = parseStatement(stmtListPT);
        if (stmt != nullptr) {
            blockAST->statements.push_back(stmt);
        }
    }

    blockPT->addChild(stmtListPT);

    if (!check(TokenType::RBRACE)) {
        reportSyntaxError(peek(),
                          "unclosed '{' block in " + contextName + "; expected '}' before end of file");
        delete blockAST;
        delete blockPT;
        return nullptr;
    }
    blockPT->addTerminal(advance()); // '}'

    if (parentPT != nullptr) {
        parentPT->addChild(blockPT);
    } else {
        delete blockPT;
    }
    return blockAST;
}

ASTNode* Parser::parseStatement(ParseTreeNode* stmtListPT) {
    const Token& startTok = peek();

    if (startTok.type == TokenType::TOKEN_RESERVED) {
        reportSyntaxError(startTok,
                          "'" + startTok.lexeme +
                          "' is an excluded C++ feature and is not supported in Citu");
        synchronizeToNextLine();
        return nullptr;
    }

    ParseTreeNode* stmtPT = new ParseTreeNode("Statement", startTok.file, startTok.line, startTok.column);

    // 1. Compound Statements (IfStmt, WhileStmt, ForStmt, SwitchStmt, bare Block)
    if (check(TokenType::KW_IF) || check(TokenType::KW_WHILE) ||
        check(TokenType::KW_FOR) || check(TokenType::KW_SWITCH) ||
        check(TokenType::LBRACE)) {
        ParseTreeNode* compPT = new ParseTreeNode("CompoundStmt", startTok.file, startTok.line, startTok.column);
        ASTNode* compAST = nullptr;

        if (check(TokenType::KW_IF)) {
            compAST = parseIfStmt(compPT);
        } else if (check(TokenType::KW_WHILE)) {
            compAST = parseWhileStmt(compPT);
        } else if (check(TokenType::KW_FOR)) {
            compAST = parseForStmt(compPT);
        } else if (check(TokenType::KW_SWITCH)) {
            compAST = parseSwitchStmt(compPT);
        } else if (check(TokenType::LBRACE)) {
            compAST = parseBlock(compPT, "nested block");
        }

        if (compAST != nullptr) {
            stmtPT->addChild(compPT);
            if (consumeTrailingNewline(stmtPT, "closing '}' of compound statement")) {
                stmtListPT->addChild(stmtPT);
                return compAST;
            }
            delete compAST;
            delete stmtPT;
            return nullptr;
        }
        delete compPT;
        delete stmtPT;
        return nullptr;
    }

    // 2. Simple Statements (terminated by ';' + NEWLINE)
    ParseTreeNode* simplePT = new ParseTreeNode("SimpleStmt", startTok.file, startTok.line, startTok.column);
    ASTNode* simpleAST = nullptr;

    if (isVarDeclStart()) {
        ParseTreeNode* varStmtPT = new ParseTreeNode("VarDeclStmt", startTok.file, startTok.line, startTok.column);
        simpleAST = parseVarDecl(varStmtPT, true);
        if (simpleAST != nullptr) {
            simplePT->addChild(varStmtPT);
        } else {
            delete varStmtPT;
        }
    } else if (check(TokenType::KW_PRINT) || check(TokenType::KW_INPUT)) {
        simpleAST = parseIOStmt(simplePT);
    } else if (check(TokenType::KW_RETURN)) {
        simpleAST = parseReturnStmt(simplePT);
    } else if (check(TokenType::KW_BREAK)) {
        simpleAST = parseBreakStmt(simplePT);
    } else if (check(TokenType::KW_CONTINUE)) {
        simpleAST = parseContinueStmt(simplePT);
    } else if (check(TokenType::IDENTIFIER) && peekNext().type == TokenType::LPAREN) {
        ParseTreeNode* callStmtPT = new ParseTreeNode("FuncCallStmt", startTok.file, startTok.line, startTok.column);
        simpleAST = parseFuncCall(callStmtPT, true);
        if (simpleAST != nullptr) {
            simplePT->addChild(callStmtPT);
        } else {
            delete callStmtPT;
        }
    } else if (check(TokenType::IDENTIFIER) || check(TokenType::INC) || check(TokenType::DEC)) {
        simpleAST = parseAssignStmt(simplePT);
    } else {
        reportSyntaxError(startTok,
                          "unexpected token '" + startTok.lexeme + "' at start of statement");
        delete simplePT;
        delete stmtPT;
        synchronizeToNextLine();
        return nullptr;
    }

    if (simpleAST == nullptr) {
        delete simplePT;
        delete stmtPT;
        return nullptr;
    }

    stmtPT->addChild(simplePT);
    if (!consumeStmtTerminator(stmtPT)) {
        delete simpleAST;
        delete stmtPT;
        return nullptr;
    }

    stmtListPT->addChild(stmtPT);
    return simpleAST;
}

// VarDecl -> ( "static" )? DeclBody
// DeclBody -> "const" ( Type | "auto" ) IDENTIFIER "=" Expr
//           | "auto" IDENTIFIER "=" Expr
//           | Type IDENTIFIER ( ArrayDimsDecl | ( "=" Expr )? )
ASTNode* Parser::parseVarDecl(ParseTreeNode* parentPT, bool allowStatic) {
    const Token& startTok = peek();
    ParseTreeNode* varDeclPT = new ParseTreeNode("VarDecl", startTok.file, startTok.line, startTok.column);

    bool isStatic = false;
    if (check(TokenType::KW_STATIC)) {
        if (!allowStatic) {
            reportSyntaxError(peek(), "'static' modifier is not allowed in this declaration context");
            delete varDeclPT;
            synchronizeToNextLine();
            return nullptr;
        }
        isStatic = true;
        varDeclPT->addTerminal(advance());
    }

    ParseTreeNode* bodyPT = new ParseTreeNode("DeclBody", peek().file, peek().line, peek().column);
    bool isConst = false;
    bool isAuto = false;
    std::string typeName;

    if (check(TokenType::KW_CONST)) {
        isConst = true;
        bodyPT->addTerminal(advance());
        if (check(TokenType::KW_AUTO)) {
            isAuto = true;
            Token autoTok = advance();
            bodyPT->addTerminal(autoTok);
            typeName = "auto";
        } else if (!parseType(bodyPT, typeName)) {
            delete bodyPT;
            delete varDeclPT;
            synchronizeToNextLine();
            return nullptr;
        }
    } else if (check(TokenType::KW_AUTO)) {
        isAuto = true;
        Token autoTok = advance();
        bodyPT->addTerminal(autoTok);
        typeName = "auto";
    } else {
        if (!parseType(bodyPT, typeName)) {
            delete bodyPT;
            delete varDeclPT;
            synchronizeToNextLine();
            return nullptr;
        }
    }

    if (!check(TokenType::IDENTIFIER)) {
        reportSyntaxError(peek(), "expected variable name in declaration");
        delete bodyPT;
        delete varDeclPT;
        synchronizeToNextLine();
        return nullptr;
    }
    Token nameTok = advance();
    bodyPT->addTerminal(nameTok);

    // Strictly reject comma-separated multi-variable declarations: int x, y = 5;
    if (check(TokenType::COMMA)) {
        reportSyntaxError(peek(),
                          "multiple variable declarations on a single line are not allowed in Citu");
        delete bodyPT;
        delete varDeclPT;
        synchronizeToNextLine();
        return nullptr;
    }

    // Check for multidimensional array declaration: Type IDENTIFIER ( "[" INT_LIT "]" )+
    if (check(TokenType::LBRACKET)) {
        if (isConst || isAuto) {
            reportSyntaxError(peek(),
                              "'const' and 'auto' cannot be applied to array declarations in Citu");
            delete bodyPT;
            delete varDeclPT;
            synchronizeToNextLine();
            return nullptr;
        }
        ArrayDeclNode* arrAST = new ArrayDeclNode(
            typeName, nameTok.lexeme, isStatic, startTok.file, startTok.line, startTok.column);
        if (!parseArrayDimsDecl(bodyPT, arrAST->dims)) {
            delete arrAST;
            delete bodyPT;
            delete varDeclPT;
            synchronizeToNextLine();
            return nullptr;
        }
        if (check(TokenType::COMMA)) {
            reportSyntaxError(peek(),
                              "multiple variable declarations on a single line are not allowed in Citu");
            delete arrAST;
            delete bodyPT;
            delete varDeclPT;
            synchronizeToNextLine();
            return nullptr;
        }
        if (check(TokenType::ASSIGN)) {
            reportSyntaxError(peek(),
                              "array initializer lists are not supported in Citu; initialize elements individually");
            delete arrAST;
            delete bodyPT;
            delete varDeclPT;
            synchronizeToNextLine();
            return nullptr;
        }
        varDeclPT->addChild(bodyPT);
        if (parentPT != nullptr) parentPT->addChild(varDeclPT);
        else delete varDeclPT;
        return arrAST;
    }

    // Enforce mandatory same-line initialization for 'const' and 'auto'
    ExprNode* initExpr = nullptr;
    if (isConst || isAuto) {
        if (!check(TokenType::ASSIGN)) {
            reportSyntaxError(peek(),
                              std::string(isConst ? "'const'" : "'auto'") +
                              " variable '" + nameTok.lexeme +
                              "' requires same-line initialization with '='");
            delete bodyPT;
            delete varDeclPT;
            synchronizeToNextLine();
            return nullptr;
        }
        bodyPT->addTerminal(advance()); // '='
        initExpr = parseExpr(bodyPT);
        if (initExpr == nullptr) {
            delete bodyPT;
            delete varDeclPT;
            return nullptr;
        }
    } else if (check(TokenType::ASSIGN)) {
        bodyPT->addTerminal(advance()); // '='
        initExpr = parseExpr(bodyPT);
        if (initExpr == nullptr) {
            delete bodyPT;
            delete varDeclPT;
            return nullptr;
        }
    }

    // Also catch comma after initializer: int x = 1, y = 2;
    if (check(TokenType::COMMA)) {
        reportSyntaxError(peek(),
                          "multiple variable declarations on a single line are not allowed in Citu");
        delete initExpr;
        delete bodyPT;
        delete varDeclPT;
        synchronizeToNextLine();
        return nullptr;
    }

    varDeclPT->addChild(bodyPT);
    if (parentPT != nullptr) parentPT->addChild(varDeclPT);
    else delete varDeclPT;

    return new VarDeclNode(typeName, nameTok.lexeme, initExpr,
                           isStatic, isConst, isAuto,
                           startTok.file, startTok.line, startTok.column);
}

// LValue -> IDENTIFIER ( ArrayDimsAccess )? ( "." IDENTIFIER ( ArrayDimsAccess )? )*
LValueNode* Parser::parseLValue(ParseTreeNode* parentPT) {
    if (!check(TokenType::IDENTIFIER)) {
        reportSyntaxError(peek(), "expected variable, array element, or struct member lvalue");
        return nullptr;
    }

    Token idTok = advance();
    ParseTreeNode* lvPT = new ParseTreeNode("LValue", idTok.file, idTok.line, idTok.column);
    lvPT->addTerminal(idTok);

    LValueNode* lvAST = new LValueNode(idTok.lexeme, idTok.file, idTok.line, idTok.column);

    if (check(TokenType::LBRACKET)) {
        ParseTreeNode* accessPT = new ParseTreeNode("ArrayDimsAccess", peek().file, peek().line, peek().column);
        while (check(TokenType::LBRACKET)) {
            accessPT->addTerminal(advance()); // '['
            ExprNode* idx = parseExpr(accessPT);
            if (idx == nullptr) {
                delete accessPT;
                delete lvAST;
                delete lvPT;
                return nullptr;
            }
            lvAST->indices.push_back(idx);
            if (!check(TokenType::RBRACKET)) {
                reportSyntaxError(peek(), "expected ']' after array index expression");
                delete accessPT;
                delete lvAST;
                delete lvPT;
                synchronizeToNextLine();
                return nullptr;
            }
            accessPT->addTerminal(advance()); // ']'
        }
        lvPT->addChild(accessPT);
    }

    while (check(TokenType::DOT)) {
        lvPT->addTerminal(advance()); // '.'
        if (!check(TokenType::IDENTIFIER)) {
            reportSyntaxError(peek(), "expected struct member name after '.'");
            delete lvAST;
            delete lvPT;
            synchronizeToNextLine();
            return nullptr;
        }
        Token memTok = advance();
        lvPT->addTerminal(memTok);
        lvAST->memberChain.push_back(memTok.lexeme);

        if (check(TokenType::LBRACKET)) {
            ParseTreeNode* accessPT = new ParseTreeNode("ArrayDimsAccess", peek().file, peek().line, peek().column);
            while (check(TokenType::LBRACKET)) {
                accessPT->addTerminal(advance());
                ExprNode* idx = parseExpr(accessPT);
                if (idx == nullptr) {
                    delete accessPT;
                    delete lvAST;
                    delete lvPT;
                    return nullptr;
                }
                lvAST->indices.push_back(idx);
                if (!check(TokenType::RBRACKET)) {
                    reportSyntaxError(peek(), "expected ']' after array index expression");
                    delete accessPT;
                    delete lvAST;
                    delete lvPT;
                    synchronizeToNextLine();
                    return nullptr;
                }
                accessPT->addTerminal(advance());
            }
            lvPT->addChild(accessPT);
        }
    }

    if (parentPT != nullptr) parentPT->addChild(lvPT);
    else delete lvPT;
    return lvAST;
}

// AssignStmt -> LValue AssignOp Expr | LValue IncDecOp | IncDecOp LValue
AssignStmtNode* Parser::parseAssignStmt(ParseTreeNode* parentPT) {
    const Token& startTok = peek();
    ParseTreeNode* assignPT = new ParseTreeNode("AssignStmt", startTok.file, startTok.line, startTok.column);

    // Prefix ++lvalue or --lvalue
    if (check(TokenType::INC) || check(TokenType::DEC)) {
        Token opTok = advance();
        ParseTreeNode* incPT = new ParseTreeNode("IncDecOp", opTok.file, opTok.line, opTok.column);
        incPT->addTerminal(opTok);
        assignPT->addChild(incPT);

        LValueNode* target = parseLValue(assignPT);
        if (target == nullptr) {
            delete assignPT;
            return nullptr;
        }
        if (parentPT != nullptr) parentPT->addChild(assignPT);
        else delete assignPT;
        return new AssignStmtNode(
            target, opTok.lexeme, nullptr, true, startTok.file, startTok.line, startTok.column);
    }

    LValueNode* target = parseLValue(assignPT);
    if (target == nullptr) {
        delete assignPT;
        return nullptr;
    }

    // Postfix lvalue++ or lvalue--
    if (check(TokenType::INC) || check(TokenType::DEC)) {
        Token opTok = advance();
        ParseTreeNode* incPT = new ParseTreeNode("IncDecOp", opTok.file, opTok.line, opTok.column);
        incPT->addTerminal(opTok);
        assignPT->addChild(incPT);

        if (parentPT != nullptr) parentPT->addChild(assignPT);
        else delete assignPT;
        return new AssignStmtNode(
            target, opTok.lexeme, nullptr, false, startTok.file, startTok.line, startTok.column);
    }

    // Standard assignment: =, +=, -=
    if (check(TokenType::ASSIGN) || check(TokenType::PLUS_ASSIGN) || check(TokenType::MINUS_ASSIGN)) {
        Token opTok = advance();
        ParseTreeNode* opPT = new ParseTreeNode("AssignOp", opTok.file, opTok.line, opTok.column);
        opPT->addTerminal(opTok);
        assignPT->addChild(opPT);

        ExprNode* rhs = parseExpr(assignPT);
        if (rhs == nullptr) {
            delete target;
            delete assignPT;
            return nullptr;
        }
        if (parentPT != nullptr) parentPT->addChild(assignPT);
        else delete assignPT;
        return new AssignStmtNode(
            target, opTok.lexeme, rhs, false, startTok.file, startTok.line, startTok.column);
    }

    reportSyntaxError(peek(),
                      "expected assignment operator ('=', '+=', '-=', '++', '--'), found '" +
                      peek().lexeme + "'");
    delete target;
    delete assignPT;
    synchronizeToNextLine();
    return nullptr;
}

FuncCallNode* Parser::parseFuncCall(ParseTreeNode* parentPT, bool asStatement) {
    Token calleeTok = advance(); // IDENTIFIER
    ParseTreeNode* callPT = new ParseTreeNode("FuncCall", calleeTok.file, calleeTok.line, calleeTok.column);
    callPT->addTerminal(calleeTok);

    if (!check(TokenType::LPAREN)) {
        reportSyntaxError(peek(), "expected '(' after function name '" + calleeTok.lexeme + "'");
        delete callPT;
        synchronizeToNextLine();
        return nullptr;
    }
    callPT->addTerminal(advance()); // '('

    FuncCallNode* callAST = new FuncCallNode(
        calleeTok.lexeme, asStatement, calleeTok.file, calleeTok.line, calleeTok.column);

    if (!check(TokenType::RPAREN)) {
        ParseTreeNode* argListPT = new ParseTreeNode("ArgList", peek().file, peek().line, peek().column);
        while (true) {
            ExprNode* arg = parseExpr(argListPT);
            if (arg == nullptr) {
                delete argListPT;
                delete callAST;
                delete callPT;
                return nullptr;
            }
            callAST->args.push_back(arg);
            if (check(TokenType::COMMA)) {
                argListPT->addTerminal(advance());
            } else {
                break;
            }
        }
        callPT->addChild(argListPT);
    }

    if (!check(TokenType::RPAREN)) {
        reportSyntaxError(peek(), "expected ')' after arguments to '" + calleeTok.lexeme + "'");
        delete callAST;
        delete callPT;
        synchronizeToNextLine();
        return nullptr;
    }
    callPT->addTerminal(advance()); // ')'

    if (parentPT != nullptr) parentPT->addChild(callPT);
    else delete callPT;
    return callAST;
}

// IOStmt -> "print" "(" ( ArgList )? ")" | "input" "(" LValue ")"
IOStmtNode* Parser::parseIOStmt(ParseTreeNode* parentPT) {
    Token ioTok = advance(); // KW_PRINT or KW_INPUT
    bool isPrint = (ioTok.type == TokenType::KW_PRINT);

    ParseTreeNode* ioPT = new ParseTreeNode("IOStmt", ioTok.file, ioTok.line, ioTok.column);
    ioPT->addTerminal(ioTok);

    if (!check(TokenType::LPAREN)) {
        reportSyntaxError(peek(), "expected '(' after '" + ioTok.lexeme + "'");
        delete ioPT;
        synchronizeToNextLine();
        return nullptr;
    }
    ioPT->addTerminal(advance()); // '('

    IOStmtNode* ioAST = new IOStmtNode(isPrint, ioTok.file, ioTok.line, ioTok.column);

    if (isPrint) {
        if (!check(TokenType::RPAREN)) {
            ParseTreeNode* argListPT = new ParseTreeNode("ArgList", peek().file, peek().line, peek().column);
            while (true) {
                ExprNode* arg = parseExpr(argListPT);
                if (arg == nullptr) {
                    delete argListPT;
                    delete ioAST;
                    delete ioPT;
                    return nullptr;
                }
                ioAST->printArgs.push_back(arg);
                if (check(TokenType::COMMA)) {
                    argListPT->addTerminal(advance());
                } else {
                    break;
                }
            }
            ioPT->addChild(argListPT);
        }
    } else {
        LValueNode* target = parseLValue(ioPT);
        if (target == nullptr) {
            delete ioAST;
            delete ioPT;
            return nullptr;
        }
        ioAST->inputTarget = target;
    }

    if (!check(TokenType::RPAREN)) {
        reportSyntaxError(peek(), "expected ')' after '" + ioTok.lexeme + "' arguments");
        delete ioAST;
        delete ioPT;
        synchronizeToNextLine();
        return nullptr;
    }
    ioPT->addTerminal(advance()); // ')'

    if (parentPT != nullptr) parentPT->addChild(ioPT);
    else delete ioPT;
    return ioAST;
}

ReturnStmtNode* Parser::parseReturnStmt(ParseTreeNode* parentPT) {
    Token retTok = advance(); // 'return'
    ParseTreeNode* retPT = new ParseTreeNode("ReturnStmt", retTok.file, retTok.line, retTok.column);
    retPT->addTerminal(retTok);

    ExprNode* val = nullptr;
    if (!check(TokenType::SEMICOLON) && !check(TokenType::TOKEN_NEWLINE) && !isAtEnd()) {
        val = parseExpr(retPT);
        if (val == nullptr) {
            delete retPT;
            return nullptr;
        }
    }

    if (parentPT != nullptr) parentPT->addChild(retPT);
    else delete retPT;
    return new ReturnStmtNode(val, retTok.file, retTok.line, retTok.column);
}

BreakStmtNode* Parser::parseBreakStmt(ParseTreeNode* parentPT) {
    Token brkTok = advance();
    ParseTreeNode* brkPT = new ParseTreeNode("BreakStmt", brkTok.file, brkTok.line, brkTok.column);
    brkPT->addTerminal(brkTok);
    if (parentPT != nullptr) parentPT->addChild(brkPT);
    else delete brkPT;
    return new BreakStmtNode(brkTok.file, brkTok.line, brkTok.column);
}

ContinueStmtNode* Parser::parseContinueStmt(ParseTreeNode* parentPT) {
    Token contTok = advance();
    ParseTreeNode* contPT = new ParseTreeNode("ContinueStmt", contTok.file, contTok.line, contTok.column);
    contPT->addTerminal(contTok);
    if (parentPT != nullptr) parentPT->addChild(contPT);
    else delete contPT;
    return new ContinueStmtNode(contTok.file, contTok.line, contTok.column);
}

// ============================================================================
// Compound Control-Flow Rules (Mandatory {} Scopes)
// ============================================================================

IfStmtNode* Parser::parseIfStmt(ParseTreeNode* compoundPT) {
    Token ifTok = advance(); // 'if'
    ParseTreeNode* ifPT = new ParseTreeNode("IfStmt", ifTok.file, ifTok.line, ifTok.column);
    ifPT->addTerminal(ifTok);

    if (!check(TokenType::LPAREN)) {
        reportSyntaxError(peek(), "expected '(' after 'if'");
        delete ifPT;
        synchronizeToNextLine();
        return nullptr;
    }
    ifPT->addTerminal(advance()); // '('

    ExprNode* cond = parseExpr(ifPT);
    if (cond == nullptr) {
        delete ifPT;
        return nullptr;
    }

    if (!check(TokenType::RPAREN)) {
        reportSyntaxError(peek(), "expected ')' after 'if' condition");
        delete cond;
        delete ifPT;
        synchronizeToNextLine();
        return nullptr;
    }
    ifPT->addTerminal(advance()); // ')'

    BlockNode* thenBlk = parseBlock(ifPT, "'if' statement");
    if (thenBlk == nullptr) {
        delete cond;
        delete ifPT;
        return nullptr;
    }

    IfStmtNode* ifAST = new IfStmtNode(cond, thenBlk, ifTok.file, ifTok.line, ifTok.column);

    while (check(TokenType::KW_ELSE)) {
        Token elseTok = advance();
        ifPT->addTerminal(elseTok);

        if (check(TokenType::KW_IF)) {
            Token elifTok = advance();
            ifPT->addTerminal(elifTok);

            if (!check(TokenType::LPAREN)) {
                reportSyntaxError(peek(), "expected '(' after 'else if'");
                delete ifAST;
                delete ifPT;
                synchronizeToNextLine();
                return nullptr;
            }
            ifPT->addTerminal(advance());

            ExprNode* elifCond = parseExpr(ifPT);
            if (elifCond == nullptr) {
                delete ifAST;
                delete ifPT;
                return nullptr;
            }

            if (!check(TokenType::RPAREN)) {
                reportSyntaxError(peek(), "expected ')' after 'else if' condition");
                delete elifCond;
                delete ifAST;
                delete ifPT;
                synchronizeToNextLine();
                return nullptr;
            }
            ifPT->addTerminal(advance());

            BlockNode* elifBlk = parseBlock(ifPT, "'else if' branch");
            if (elifBlk == nullptr) {
                delete elifCond;
                delete ifAST;
                delete ifPT;
                return nullptr;
            }
            ifAST->elseIfBranches.push_back(
                new ElseIfBranch(elifCond, elifBlk, elifTok.line, elifTok.column));
        } else {
            BlockNode* elseBlk = parseBlock(ifPT, "'else' branch");
            if (elseBlk == nullptr) {
                delete ifAST;
                delete ifPT;
                return nullptr;
            }
            ifAST->elseBlock = elseBlk;
            break;
        }
    }

    compoundPT->addChild(ifPT);
    return ifAST;
}

WhileStmtNode* Parser::parseWhileStmt(ParseTreeNode* compoundPT) {
    Token whileTok = advance(); // 'while'
    ParseTreeNode* whilePT = new ParseTreeNode("WhileStmt", whileTok.file, whileTok.line, whileTok.column);
    whilePT->addTerminal(whileTok);

    if (!check(TokenType::LPAREN)) {
        reportSyntaxError(peek(), "expected '(' after 'while'");
        delete whilePT;
        synchronizeToNextLine();
        return nullptr;
    }
    whilePT->addTerminal(advance());

    ExprNode* cond = parseExpr(whilePT);
    if (cond == nullptr) {
        delete whilePT;
        return nullptr;
    }

    if (!check(TokenType::RPAREN)) {
        reportSyntaxError(peek(), "expected ')' after 'while' condition");
        delete cond;
        delete whilePT;
        synchronizeToNextLine();
        return nullptr;
    }
    whilePT->addTerminal(advance());

    BlockNode* body = parseBlock(whilePT, "'while' loop");
    if (body == nullptr) {
        delete cond;
        delete whilePT;
        return nullptr;
    }

    compoundPT->addChild(whilePT);
    return new WhileStmtNode(cond, body, whileTok.file, whileTok.line, whileTok.column);
}

ForStmtNode* Parser::parseForStmt(ParseTreeNode* compoundPT) {
    Token forTok = advance(); // 'for'
    ParseTreeNode* forPT = new ParseTreeNode("ForStmt", forTok.file, forTok.line, forTok.column);
    forPT->addTerminal(forTok);

    if (!check(TokenType::LPAREN)) {
        reportSyntaxError(peek(), "expected '(' after 'for'");
        delete forPT;
        synchronizeToNextLine();
        return nullptr;
    }
    forPT->addTerminal(advance()); // '('

    // 1. Optional ForInit (VarDecl or AssignStmt)
    ASTNode* initAST = nullptr;
    if (!check(TokenType::SEMICOLON)) {
        ParseTreeNode* initPT = new ParseTreeNode("ForInit", peek().file, peek().line, peek().column);
        if (isVarDeclStart()) {
            initAST = parseVarDecl(initPT, false);
        } else {
            initAST = parseAssignStmt(initPT);
        }
        if (initAST == nullptr) {
            delete initPT;
            delete forPT;
            return nullptr;
        }
        forPT->addChild(initPT);
    }

    if (!check(TokenType::SEMICOLON)) {
        reportSyntaxError(peek(), "expected ';' after 'for' loop initializer");
        delete initAST;
        delete forPT;
        synchronizeToNextLine();
        return nullptr;
    }
    forPT->addTerminal(advance()); // first ';'

    // 2. Optional condition Expr
    ExprNode* condAST = nullptr;
    if (!check(TokenType::SEMICOLON)) {
        condAST = parseExpr(forPT);
        if (condAST == nullptr) {
            delete initAST;
            delete forPT;
            return nullptr;
        }
    }

    if (!check(TokenType::SEMICOLON)) {
        reportSyntaxError(peek(), "expected ';' after 'for' loop condition");
        delete initAST;
        delete condAST;
        delete forPT;
        synchronizeToNextLine();
        return nullptr;
    }
    forPT->addTerminal(advance()); // second ';'

    // 3. Optional ForUpdate (AssignStmt)
    AssignStmtNode* updateAST = nullptr;
    if (!check(TokenType::RPAREN)) {
        ParseTreeNode* updPT = new ParseTreeNode("ForUpdate", peek().file, peek().line, peek().column);
        updateAST = parseAssignStmt(updPT);
        if (updateAST == nullptr) {
            delete updPT;
            delete initAST;
            delete condAST;
            delete forPT;
            return nullptr;
        }
        forPT->addChild(updPT);
    }

    if (!check(TokenType::RPAREN)) {
        reportSyntaxError(peek(), "expected ')' at end of 'for' loop header");
        delete initAST;
        delete condAST;
        delete updateAST;
        delete forPT;
        synchronizeToNextLine();
        return nullptr;
    }
    forPT->addTerminal(advance()); // ')'

    BlockNode* body = parseBlock(forPT, "'for' loop");
    if (body == nullptr) {
        delete initAST;
        delete condAST;
        delete updateAST;
        delete forPT;
        return nullptr;
    }

    compoundPT->addChild(forPT);
    return new ForStmtNode(initAST, condAST, updateAST, body,
                           forTok.file, forTok.line, forTok.column);
}

// SwitchStmt -> "switch" "(" Expr ")" "{" NEWLINE CaseList "}"
SwitchStmtNode* Parser::parseSwitchStmt(ParseTreeNode* compoundPT) {
    Token swTok = advance(); // 'switch'
    ParseTreeNode* swPT = new ParseTreeNode("SwitchStmt", swTok.file, swTok.line, swTok.column);
    swPT->addTerminal(swTok);

    if (!check(TokenType::LPAREN)) {
        reportSyntaxError(peek(), "expected '(' after 'switch'");
        delete swPT;
        synchronizeToNextLine();
        return nullptr;
    }
    swPT->addTerminal(advance()); // '('

    ExprNode* cond = parseExpr(swPT);
    if (cond == nullptr) {
        delete swPT;
        return nullptr;
    }

    if (!check(TokenType::RPAREN)) {
        reportSyntaxError(peek(), "expected ')' after 'switch' expression");
        delete cond;
        delete swPT;
        synchronizeToNextLine();
        return nullptr;
    }
    swPT->addTerminal(advance()); // ')'

    if (!check(TokenType::LBRACE)) {
        reportSyntaxError(peek(), "mandatory '{' expected to open 'switch' body");
        delete cond;
        delete swPT;
        synchronizeToNextLine();
        return nullptr;
    }
    swPT->addTerminal(advance()); // '{'

    if (!consumeTrailingNewline(swPT, "'switch' opening '{'")) {
        delete cond;
        delete swPT;
        return nullptr;
    }

    ParseTreeNode* caseListPT = new ParseTreeNode("CaseList", peek().file, peek().line, peek().column);
    SwitchStmtNode* swAST = new SwitchStmtNode(cond, swTok.file, swTok.line, swTok.column);

    while (!isAtEnd() && !check(TokenType::RBRACE)) {
        if (check(TokenType::TOKEN_NEWLINE)) {
            advance();
            continue;
        }

        if (check(TokenType::KW_CASE)) {
            Token caseTok = advance();
            ParseTreeNode* casePT = new ParseTreeNode("CaseClause", caseTok.file, caseTok.line, caseTok.column);
            casePT->addTerminal(caseTok);

            ParseTreeNode* lblPT = new ParseTreeNode("CaseLabel", peek().file, peek().line, peek().column);
            std::string labelStr;

            if (check(TokenType::MINUS)) {
                Token minusTok = advance();
                lblPT->addTerminal(minusTok);
                if (!check(TokenType::INT_LIT)) {
                    reportSyntaxError(peek(), "expected integer literal after '-' in case label");
                    delete lblPT;
                    delete casePT;
                    synchronizeToNextLine();
                    continue;
                }
                Token intTok = advance();
                lblPT->addTerminal(intTok);
                labelStr = "-" + intTok.lexeme;
            } else if (check(TokenType::INT_LIT) || check(TokenType::CHAR_LIT)) {
                Token litTok = advance();
                lblPT->addTerminal(litTok);
                labelStr = litTok.lexeme;
            } else {
                reportSyntaxError(peek(),
                                  "case label must be an integer or character constant, found '" +
                                  peek().lexeme + "'");
                delete lblPT;
                delete casePT;
                synchronizeToNextLine();
                continue;
            }
            casePT->addChild(lblPT);

            if (!check(TokenType::COLON)) {
                reportSyntaxError(peek(), "expected ':' after case label");
                delete casePT;
                synchronizeToNextLine();
                continue;
            }
            casePT->addTerminal(advance()); // ':'

            BlockNode* caseBlk = parseBlock(casePT, "'case " + labelStr + "'");
            if (caseBlk == nullptr) {
                delete casePT;
                continue;
            }
            if (!consumeTrailingNewline(casePT, "closing '}' of 'case' block")) {
                delete caseBlk;
                delete casePT;
                continue;
            }
            caseListPT->addChild(casePT);
            swAST->cases.push_back(
                new CaseNode(labelStr, caseBlk, caseTok.file, caseTok.line, caseTok.column));
        } else if (check(TokenType::KW_DEFAULT)) {
            Token defTok = advance();
            ParseTreeNode* defPT = new ParseTreeNode("DefaultClause", defTok.file, defTok.line, defTok.column);
            defPT->addTerminal(defTok);

            if (!check(TokenType::COLON)) {
                reportSyntaxError(peek(), "expected ':' after 'default'");
                delete defPT;
                synchronizeToNextLine();
                continue;
            }
            defPT->addTerminal(advance()); // ':'

            BlockNode* defBlk = parseBlock(defPT, "'default' clause");
            if (defBlk == nullptr) {
                delete defPT;
                continue;
            }
            if (!consumeTrailingNewline(defPT, "closing '}' of 'default' block")) {
                delete defBlk;
                delete defPT;
                continue;
            }
            caseListPT->addChild(defPT);
            if (swAST->defaultBlock != nullptr) {
                reportSyntaxError(defTok, "multiple 'default' clauses in a single 'switch' statement");
                delete defBlk;
            } else {
                swAST->defaultBlock = defBlk;
            }
        } else {
            reportSyntaxError(peek(),
                              "expected 'case' or 'default' inside 'switch' body, found '" +
                              peek().lexeme + "'");
            synchronizeToNextLine();
        }
    }

    swPT->addChild(caseListPT);

    if (!check(TokenType::RBRACE)) {
        reportSyntaxError(peek(), "unclosed 'switch' statement; expected '}'");
        delete swAST;
        delete swPT;
        return nullptr;
    }
    swPT->addTerminal(advance()); // '}'

    compoundPT->addChild(swPT);
    return swAST;
}

// ============================================================================
// Expression Precedence Hierarchy (Lowest -> Highest Precedence)
// ============================================================================

ExprNode* Parser::parseExpr(ParseTreeNode* parentPT) {
    ParseTreeNode* exprPT = new ParseTreeNode("Expr", peek().file, peek().line, peek().column);
    ExprNode* res = parseOrExpr(exprPT);
    if (res == nullptr) {
        delete exprPT;
        return nullptr;
    }
    if (parentPT != nullptr) parentPT->addChild(exprPT);
    else delete exprPT;
    return res;
}

// OrExpr -> AndExpr ( ( "||" | "or" ) AndExpr )*
ExprNode* Parser::parseOrExpr(ParseTreeNode* parentPT) {
    ParseTreeNode* orPT = new ParseTreeNode("OrExpr", peek().file, peek().line, peek().column);
    ExprNode* left = parseAndExpr(orPT);
    if (left == nullptr) {
        delete orPT;
        return nullptr;
    }

    while (check(TokenType::OP_OR)) {
        Token opTok = advance();
        orPT->addTerminal(opTok);
        ExprNode* right = parseAndExpr(orPT);
        if (right == nullptr) {
            delete left;
            delete orPT;
            return nullptr;
        }
        left = new BinaryExprNode(opTok.lexeme, left, right, opTok.file, opTok.line, opTok.column);
    }

    if (parentPT != nullptr) parentPT->addChild(orPT);
    else delete orPT;
    return left;
}

// AndExpr -> EqualityExpr ( ( "&&" | "and" ) EqualityExpr )*
ExprNode* Parser::parseAndExpr(ParseTreeNode* parentPT) {
    ParseTreeNode* andPT = new ParseTreeNode("AndExpr", peek().file, peek().line, peek().column);
    ExprNode* left = parseEqualityExpr(andPT);
    if (left == nullptr) {
        delete andPT;
        return nullptr;
    }

    while (check(TokenType::OP_AND)) {
        Token opTok = advance();
        andPT->addTerminal(opTok);
        ExprNode* right = parseEqualityExpr(andPT);
        if (right == nullptr) {
            delete left;
            delete andPT;
            return nullptr;
        }
        left = new BinaryExprNode(opTok.lexeme, left, right, opTok.file, opTok.line, opTok.column);
    }

    if (parentPT != nullptr) parentPT->addChild(andPT);
    else delete andPT;
    return left;
}

// EqualityExpr -> RelationalExpr ( ( "==" | "!=" ) RelationalExpr )?  [non-associative]
ExprNode* Parser::parseEqualityExpr(ParseTreeNode* parentPT) {
    ParseTreeNode* eqPT = new ParseTreeNode("EqualityExpr", peek().file, peek().line, peek().column);
    ExprNode* left = parseRelationalExpr(eqPT);
    if (left == nullptr) {
        delete eqPT;
        return nullptr;
    }

    if (check(TokenType::EQ) || check(TokenType::NEQ)) {
        Token opTok = advance();
        eqPT->addTerminal(opTok);
        ExprNode* right = parseRelationalExpr(eqPT);
        if (right == nullptr) {
            delete left;
            delete eqPT;
            return nullptr;
        }
        left = new BinaryExprNode(opTok.lexeme, left, right, opTok.file, opTok.line, opTok.column);

        if (check(TokenType::EQ) || check(TokenType::NEQ)) {
            reportSyntaxError(peek(),
                              "equality operators ('==', '!=') are non-associative and cannot be chained in Citu");
            delete left;
            delete eqPT;
            synchronizeToNextLine();
            return nullptr;
        }
    }

    if (parentPT != nullptr) parentPT->addChild(eqPT);
    else delete eqPT;
    return left;
}

// RelationalExpr -> AdditiveExpr ( ( "<" | ">" | "<=" | ">=" ) AdditiveExpr )?  [non-associative]
ExprNode* Parser::parseRelationalExpr(ParseTreeNode* parentPT) {
    ParseTreeNode* relPT = new ParseTreeNode("RelationalExpr", peek().file, peek().line, peek().column);
    ExprNode* left = parseAdditiveExpr(relPT);
    if (left == nullptr) {
        delete relPT;
        return nullptr;
    }

    if (check(TokenType::LT) || check(TokenType::GT) ||
        check(TokenType::LE) || check(TokenType::GE)) {
        Token opTok = advance();
        relPT->addTerminal(opTok);
        ExprNode* right = parseAdditiveExpr(relPT);
        if (right == nullptr) {
            delete left;
            delete relPT;
            return nullptr;
        }
        left = new BinaryExprNode(opTok.lexeme, left, right, opTok.file, opTok.line, opTok.column);

        if (check(TokenType::LT) || check(TokenType::GT) ||
            check(TokenType::LE) || check(TokenType::GE)) {
            reportSyntaxError(peek(),
                              "relational operators ('<', '>', '<=', '>=') are non-associative and cannot be chained in Citu");
            delete left;
            delete relPT;
            synchronizeToNextLine();
            return nullptr;
        }
    }

    if (parentPT != nullptr) parentPT->addChild(relPT);
    else delete relPT;
    return left;
}

// AdditiveExpr -> MultiplicativeExpr ( ( "+" | "-" ) MultiplicativeExpr )*
ExprNode* Parser::parseAdditiveExpr(ParseTreeNode* parentPT) {
    ParseTreeNode* addPT = new ParseTreeNode("AdditiveExpr", peek().file, peek().line, peek().column);
    ExprNode* left = parseMultiplicativeExpr(addPT);
    if (left == nullptr) {
        delete addPT;
        return nullptr;
    }

    while (check(TokenType::PLUS) || check(TokenType::MINUS)) {
        Token opTok = advance();
        addPT->addTerminal(opTok);
        ExprNode* right = parseMultiplicativeExpr(addPT);
        if (right == nullptr) {
            delete left;
            delete addPT;
            return nullptr;
        }
        left = new BinaryExprNode(opTok.lexeme, left, right, opTok.file, opTok.line, opTok.column);
    }

    if (parentPT != nullptr) parentPT->addChild(addPT);
    else delete addPT;
    return left;
}

// MultiplicativeExpr -> UnaryExpr ( ( "*" | "/" | "%" ) UnaryExpr )*
ExprNode* Parser::parseMultiplicativeExpr(ParseTreeNode* parentPT) {
    ParseTreeNode* mulPT = new ParseTreeNode("MultiplicativeExpr", peek().file, peek().line, peek().column);
    ExprNode* left = parseUnaryExpr(mulPT);
    if (left == nullptr) {
        delete mulPT;
        return nullptr;
    }

    while (check(TokenType::STAR) || check(TokenType::SLASH) || check(TokenType::PERCENT)) {
        Token opTok = advance();
        mulPT->addTerminal(opTok);
        ExprNode* right = parseUnaryExpr(mulPT);
        if (right == nullptr) {
            delete left;
            delete mulPT;
            return nullptr;
        }
        left = new BinaryExprNode(opTok.lexeme, left, right, opTok.file, opTok.line, opTok.column);
    }

    if (parentPT != nullptr) parentPT->addChild(mulPT);
    else delete mulPT;
    return left;
}

// UnaryExpr -> ( "!" | "not" | "-" ) UnaryExpr | PostfixExpr
ExprNode* Parser::parseUnaryExpr(ParseTreeNode* parentPT) {
    ParseTreeNode* unPT = new ParseTreeNode("UnaryExpr", peek().file, peek().line, peek().column);

    if (check(TokenType::INC) || check(TokenType::DEC)) {
        reportSyntaxError(peek(),
                          "'++' and '--' are standalone statements in Citu and cannot be used inside expressions");
        delete unPT;
        synchronizeToNextLine();
        return nullptr;
    }

    if (check(TokenType::OP_NOT) || check(TokenType::MINUS)) {
        Token opTok = advance();
        unPT->addTerminal(opTok);
        ExprNode* operand = parseUnaryExpr(unPT);
        if (operand == nullptr) {
            delete unPT;
            return nullptr;
        }
        if (parentPT != nullptr) parentPT->addChild(unPT);
        else delete unPT;
        return new UnaryExprNode(opTok.lexeme, operand, opTok.file, opTok.line, opTok.column);
    }

    ExprNode* post = parsePostfixExpr(unPT);
    if (post == nullptr) {
        delete unPT;
        return nullptr;
    }
    if (parentPT != nullptr) parentPT->addChild(unPT);
    else delete unPT;
    return post;
}

// PostfixExpr -> PrimaryExpr ( ArrayDimsAccess | "." IDENTIFIER )*
ExprNode* Parser::parsePostfixExpr(ParseTreeNode* parentPT) {
    ParseTreeNode* postPT = new ParseTreeNode("PostfixExpr", peek().file, peek().line, peek().column);
    ExprNode* expr = parsePrimaryExpr(postPT);
    if (expr == nullptr) {
        delete postPT;
        return nullptr;
    }

    while (check(TokenType::LBRACKET) || check(TokenType::DOT)) {
        if (check(TokenType::LBRACKET)) {
            ParseTreeNode* accPT = new ParseTreeNode("ArrayDimsAccess", peek().file, peek().line, peek().column);
            std::string arrName = "";
            if (IdentifierExprNode* idNode = dynamic_cast<IdentifierExprNode*>(expr)) {
                arrName = idNode->name;
            }
            ArrayAccessExprNode* arrAST = new ArrayAccessExprNode(
                arrName, expr->file, expr->line, expr->column);
            delete expr;
            expr = nullptr;

            while (check(TokenType::LBRACKET)) {
                accPT->addTerminal(advance()); // '['
                ExprNode* idx = parseExpr(accPT);
                if (idx == nullptr) {
                    delete accPT;
                    delete arrAST;
                    delete postPT;
                    return nullptr;
                }
                arrAST->indices.push_back(idx);
                if (!check(TokenType::RBRACKET)) {
                    reportSyntaxError(peek(), "expected ']' after array index expression");
                    delete accPT;
                    delete arrAST;
                    delete postPT;
                    synchronizeToNextLine();
                    return nullptr;
                }
                accPT->addTerminal(advance()); // ']'
            }
            postPT->addChild(accPT);
            expr = arrAST;
        } else if (check(TokenType::DOT)) {
            Token dotTok = advance();
            postPT->addTerminal(dotTok);
            if (!check(TokenType::IDENTIFIER)) {
                reportSyntaxError(peek(), "expected struct member name after '.'");
                delete expr;
                delete postPT;
                synchronizeToNextLine();
                return nullptr;
            }
            Token memTok = advance();
            postPT->addTerminal(memTok);
            expr = new MemberAccessExprNode(
                expr, memTok.lexeme, dotTok.file, dotTok.line, dotTok.column);
        }
    }

    if (check(TokenType::INC) || check(TokenType::DEC)) {
        reportSyntaxError(peek(),
                          "'++' and '--' are standalone statements in Citu and cannot be used inside expressions");
        delete expr;
        delete postPT;
        synchronizeToNextLine();
        return nullptr;
    }

    if (parentPT != nullptr) parentPT->addChild(postPT);
    else delete postPT;
    return expr;
}

// PrimaryExpr -> INT_LIT | FLOAT_LIT | CHAR_LIT | STRING_LIT | BOOL_LIT
//              | FuncCall | IDENTIFIER | "(" Expr ")"
ExprNode* Parser::parsePrimaryExpr(ParseTreeNode* parentPT) {
    const Token& tok = peek();
    ParseTreeNode* primPT = new ParseTreeNode("PrimaryExpr", tok.file, tok.line, tok.column);

    if (check(TokenType::INT_LIT)) {
        Token t = advance();
        primPT->addTerminal(t);
        if (parentPT != nullptr) parentPT->addChild(primPT);
        else delete primPT;
        return new LiteralNode(LiteralKind::Int, t.lexeme, t.file, t.line, t.column);
    }

    if (check(TokenType::FLOAT_LIT)) {
        Token t = advance();
        primPT->addTerminal(t);
        if (parentPT != nullptr) parentPT->addChild(primPT);
        else delete primPT;
        return new LiteralNode(LiteralKind::Float, t.lexeme, t.file, t.line, t.column);
    }

    if (check(TokenType::CHAR_LIT)) {
        Token t = advance();
        primPT->addTerminal(t);
        if (parentPT != nullptr) parentPT->addChild(primPT);
        else delete primPT;
        return new LiteralNode(LiteralKind::Char, t.lexeme, t.file, t.line, t.column);
    }

    if (check(TokenType::STRING_LIT)) {
        Token t = advance();
        primPT->addTerminal(t);
        if (parentPT != nullptr) parentPT->addChild(primPT);
        else delete primPT;
        return new LiteralNode(LiteralKind::String, t.lexeme, t.file, t.line, t.column);
    }

    if (check(TokenType::BOOL_LIT)) {
        Token t = advance();
        primPT->addTerminal(t);
        if (parentPT != nullptr) parentPT->addChild(primPT);
        else delete primPT;
        return new LiteralNode(LiteralKind::Bool, t.lexeme, t.file, t.line, t.column);
    }

    if (check(TokenType::IDENTIFIER)) {
        // LL(2) lookahead: IDENTIFIER "(" is a FuncCall, otherwise a variable IDENTIFIER
        if (peekNext().type == TokenType::LPAREN) {
            FuncCallNode* call = parseFuncCall(primPT, false);
            if (call == nullptr) {
                delete primPT;
                return nullptr;
            }
            if (parentPT != nullptr) parentPT->addChild(primPT);
            else delete primPT;
            return call;
        }
        Token t = advance();
        primPT->addTerminal(t);
        if (parentPT != nullptr) parentPT->addChild(primPT);
        else delete primPT;
        return new IdentifierExprNode(t.lexeme, t.file, t.line, t.column);
    }

    if (check(TokenType::LPAREN)) {
        primPT->addTerminal(advance()); // '('
        ExprNode* inner = parseExpr(primPT);
        if (inner == nullptr) {
            delete primPT;
            return nullptr;
        }
        if (!check(TokenType::RPAREN)) {
            reportSyntaxError(peek(), "expected ')' after parenthesized expression");
            delete inner;
            delete primPT;
            synchronizeToNextLine();
            return nullptr;
        }
        primPT->addTerminal(advance()); // ')'
        if (parentPT != nullptr) parentPT->addChild(primPT);
        else delete primPT;
        return inner;
    }

    reportSyntaxError(tok,
                      "expected expression, found '" + tok.lexeme + "'");
    delete primPT;
    synchronizeToNextLine();
    return nullptr;
}

} // namespace citu

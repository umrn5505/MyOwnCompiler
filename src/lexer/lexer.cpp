#include "../../include/lexer/lexer.hpp"
#include <cctype>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace citu {

Lexer::Lexer(const std::string& preprocessedSource,
             const std::string& sourceFileName,
             ErrorList& errors)
    : source_(preprocessedSource),
      rootFile_(sourceFileName),
      currentFile_(sourceFileName),
      pos_(0),
      line_(1),
      col_(1),
      atLineStart_(true),
      hasTokensOnLine_(false),
      keywords_(),
      errors_(errors) {}

bool Lexer::isAtEnd() const {
    return pos_ >= source_.size();
}

char Lexer::peek() const {
    if (isAtEnd()) return '\0';
    return source_[pos_];
}

char Lexer::peekNext() const {
    if (pos_ + 1 >= source_.size()) return '\0';
    return source_[pos_ + 1];
}

char Lexer::advance() {
    char c = source_[pos_++];
    if (c == '\n') {
        ++line_;
        col_ = 1;
        atLineStart_ = true;
    } else {
        ++col_;
        if (c != ' ' && c != '\t' && c != '\r') {
            atLineStart_ = false;
        }
    }
    return c;
}

bool Lexer::isValidEscapeChar(char c) {
    return c == 'n' || c == 't' || c == 'r' || c == '0' ||
           c == '\\' || c == '\'' || c == '"';
}

void Lexer::emitToken(TokenStream& stream, TokenType type, const std::string& lexeme,
                      int startLine, int startCol) {
    stream.push(Token(type, lexeme, currentFile_, startLine, startCol));
    if (type != TokenType::TOKEN_NEWLINE && type != TokenType::TOKEN_EOF) {
        hasTokensOnLine_ = true;
    }
}

void Lexer::skipLineOnError() {
    while (!isAtEnd() && peek() != '\n') {
        advance();
    }
    if (!isAtEnd() && peek() == '\n') {
        advance(); // consumes '\n', increments line_, resets col_ = 1
    }
    hasTokensOnLine_ = false;
    atLineStart_ = true;
}

// Consumes "#line N "filename"\n" markers emitted by the Preprocessor
bool Lexer::tryConsumeLineDirective() {
    if (!atLineStart_ || peek() != '#') {
        return false;
    }
    const std::string prefix = "#line ";
    if (source_.compare(pos_, prefix.size(), prefix) != 0) {
        return false;
    }

    size_t i = pos_ + prefix.size();
    while (i < source_.size() && (source_[i] == ' ' || source_[i] == '\t')) {
        ++i;
    }

    int parsedLine = 0;
    bool hasDigits = false;
    while (i < source_.size() && std::isdigit(static_cast<unsigned char>(source_[i]))) {
        hasDigits = true;
        parsedLine = parsedLine * 10 + (source_[i] - '0');
        ++i;
    }
    if (!hasDigits) {
        return false;
    }

    while (i < source_.size() && (source_[i] == ' ' || source_[i] == '\t')) {
        ++i;
    }

    std::string parsedFile = currentFile_;
    if (i < source_.size() && source_[i] == '"') {
        ++i;
        size_t startFile = i;
        while (i < source_.size() && source_[i] != '"' && source_[i] != '\n') {
            ++i;
        }
        parsedFile = source_.substr(startFile, i - startFile);
        if (i < source_.size() && source_[i] == '"') {
            ++i;
        }
    }

    while (i < source_.size() && source_[i] != '\n') {
        ++i;
    }
    if (i < source_.size() && source_[i] == '\n') {
        ++i;
    }

    pos_ = i;
    line_ = parsedLine;
    col_ = 1;
    currentFile_ = parsedFile;
    atLineStart_ = true;
    hasTokensOnLine_ = false;
    return true;
}

void Lexer::scanIdentifierOrKeyword(TokenStream& stream, int startLine, int startCol) {
    std::string lexeme;
    while (!isAtEnd() &&
           (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_')) {
        lexeme.push_back(advance());
    }

    TokenType type = keywords_.classifyIdentifier(lexeme);
    emitToken(stream, type, lexeme, startLine, startCol);
}

void Lexer::scanNumber(TokenStream& stream, int startLine, int startCol) {
    std::string lexeme;
    while (!isAtEnd() && std::isdigit(static_cast<unsigned char>(peek()))) {
        lexeme.push_back(advance());
    }

    bool isFloat = false;
    bool malformed = false;
    std::string errorReason;

    // Check for decimal point
    if (!isAtEnd() && peek() == '.') {
        isFloat = true;
        lexeme.push_back(advance()); // consume '.'

        if (isAtEnd() || !std::isdigit(static_cast<unsigned char>(peek()))) {
            malformed = true;
            errorReason = "malformed float literal '" + lexeme +
                          "': expected digits after decimal point";
        } else {
            while (!isAtEnd() && std::isdigit(static_cast<unsigned char>(peek()))) {
                lexeme.push_back(advance());
            }
            // Check for multiple decimal points (e.g., 12.34.56)
            if (!isAtEnd() && peek() == '.') {
                malformed = true;
                while (!isAtEnd() &&
                       (std::isdigit(static_cast<unsigned char>(peek())) || peek() == '.')) {
                    lexeme.push_back(advance());
                }
                errorReason = "malformed float literal '" + lexeme +
                              "': multiple decimal points are not allowed";
            }
        }
    }

    // Check for invalid trailing identifier characters immediately attached to number (e.g., 99var)
    if (!isAtEnd() &&
        (std::isalpha(static_cast<unsigned char>(peek())) || peek() == '_')) {
        malformed = true;
        while (!isAtEnd() &&
               (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_')) {
            lexeme.push_back(advance());
        }
        errorReason = "malformed numeric literal '" + lexeme +
                      "': invalid trailing identifier characters";
    }

    // Check leading zero rule on multi-digit integer literals (e.g., 05)
    if (!malformed && !isFloat && lexeme.size() > 1 && lexeme[0] == '0') {
        malformed = true;
        errorReason = "invalid integer literal '" + lexeme +
                      "': leading zeros are not permitted";
    }

    if (malformed) {
        errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, startCol, errorReason);
        skipLineOnError();
        return;
    }

    emitToken(stream, isFloat ? TokenType::FLOAT_LIT : TokenType::INT_LIT,
              lexeme, startLine, startCol);
}

void Lexer::scanStringLiteral(TokenStream& stream, int startLine, int startCol) {
    std::string lexeme;
    lexeme.push_back(advance()); // opening '"'

    bool hasEscapeError = false;
    while (!isAtEnd() && peek() != '"' && peek() != '\n') {
        char c = advance();
        lexeme.push_back(c);
        if (c == '\\') {
            if (isAtEnd() || peek() == '\n') {
                errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, startCol,
                                    "unterminated string literal");
                skipLineOnError();
                return;
            }
            char esc = advance();
            lexeme.push_back(esc);
            if (!isValidEscapeChar(esc)) {
                errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, col_ - 2,
                                    std::string("invalid escape sequence '\\") + esc +
                                    "' in string literal");
                hasEscapeError = true;
            }
        }
    }

    if (isAtEnd() || peek() == '\n') {
        errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, startCol,
                            "unterminated string literal");
        skipLineOnError();
        return;
    }

    lexeme.push_back(advance()); // closing '"'
    if (hasEscapeError) {
        skipLineOnError();
        return;
    }
    emitToken(stream, TokenType::STRING_LIT, lexeme, startLine, startCol);
}

void Lexer::scanCharLiteral(TokenStream& stream, int startLine, int startCol) {
    std::string lexeme;
    lexeme.push_back(advance()); // opening '\''

    std::string body;
    while (!isAtEnd() && peek() != '\'' && peek() != '\n') {
        char c = advance();
        lexeme.push_back(c);
        body.push_back(c);
        if (c == '\\' && !isAtEnd() && peek() != '\n') {
            char esc = advance();
            lexeme.push_back(esc);
            body.push_back(esc);
        }
    }

    if (isAtEnd() || peek() == '\n') {
        errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, startCol,
                            "unterminated character literal");
        skipLineOnError();
        return;
    }

    lexeme.push_back(advance()); // closing '\''

    if (body.empty()) {
        errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, startCol,
                            "empty character literal '' is not allowed");
        skipLineOnError();
        return;
    }

    if (body[0] == '\\') {
        if (body.size() != 2 || !isValidEscapeChar(body[1])) {
            errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, startCol,
                                "invalid escape sequence in character literal " + lexeme);
            skipLineOnError();
            return;
        }
    } else if (body.size() != 1) {
        errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, startCol,
                            "multi-character literal " + lexeme + " is not allowed");
        skipLineOnError();
        return;
    }

    emitToken(stream, TokenType::CHAR_LIT, lexeme, startLine, startCol);
}

TokenStream Lexer::tokenize() {
    TokenStream stream;

    while (!isAtEnd()) {
        // 1. Check for Preprocessor #line markers at the start of a line
        if (atLineStart_ && peek() == '#') {
            if (tryConsumeLineDirective()) {
                continue;
            }
        }

        char c = peek();

        // 2. Skip horizontal whitespace
        if (c == ' ' || c == '\t' || c == '\r') {
            advance();
            continue;
        }

        // 3. Handle NEWLINE (collapsing blank lines)
        if (c == '\n') {
            int nlLine = line_;
            int nlCol = col_;
            advance();
            if (hasTokensOnLine_) {
                emitToken(stream, TokenType::TOKEN_NEWLINE, "\\n", nlLine, nlCol);
                hasTokensOnLine_ = false;
            }
            continue;
        }

        int startLine = line_;
        int startCol = col_;

        // 4. Identifiers & Keywords
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            scanIdentifierOrKeyword(stream, startLine, startCol);
            continue;
        }

        // 5. Numeric Literals (INT_LIT and FLOAT_LIT)
        if (std::isdigit(static_cast<unsigned char>(c))) {
            scanNumber(stream, startLine, startCol);
            continue;
        }

        // 6. String Literals
        if (c == '"') {
            scanStringLiteral(stream, startLine, startCol);
            continue;
        }

        // 7. Character Literals
        if (c == '\'') {
            scanCharLiteral(stream, startLine, startCol);
            continue;
        }

        // 8. Operators & Punctuation (Longest-Match)
        char next = peekNext();
        switch (c) {
            case '+':
                advance();
                if (next == '+') {
                    advance();
                    emitToken(stream, TokenType::INC, "++", startLine, startCol);
                } else if (next == '=') {
                    advance();
                    emitToken(stream, TokenType::PLUS_ASSIGN, "+=", startLine, startCol);
                } else {
                    emitToken(stream, TokenType::PLUS, "+", startLine, startCol);
                }
                break;

            case '-':
                advance();
                if (next == '-') {
                    advance();
                    emitToken(stream, TokenType::DEC, "--", startLine, startCol);
                } else if (next == '=') {
                    advance();
                    emitToken(stream, TokenType::MINUS_ASSIGN, "-=", startLine, startCol);
                } else {
                    emitToken(stream, TokenType::MINUS, "-", startLine, startCol);
                }
                break;

            case '*':
                advance();
                emitToken(stream, TokenType::STAR, "*", startLine, startCol);
                break;

            case '/':
                advance();
                emitToken(stream, TokenType::SLASH, "/", startLine, startCol);
                break;

            case '%':
                advance();
                emitToken(stream, TokenType::PERCENT, "%", startLine, startCol);
                break;

            case '=':
                advance();
                if (next == '=') {
                    advance();
                    emitToken(stream, TokenType::EQ, "==", startLine, startCol);
                } else {
                    emitToken(stream, TokenType::ASSIGN, "=", startLine, startCol);
                }
                break;

            case '!':
                advance();
                if (next == '=') {
                    advance();
                    emitToken(stream, TokenType::NEQ, "!=", startLine, startCol);
                } else {
                    emitToken(stream, TokenType::OP_NOT, "!", startLine, startCol);
                }
                break;

            case '<':
                advance();
                if (next == '=') {
                    advance();
                    emitToken(stream, TokenType::LE, "<=", startLine, startCol);
                } else {
                    emitToken(stream, TokenType::LT, "<", startLine, startCol);
                }
                break;

            case '>':
                advance();
                if (next == '=') {
                    advance();
                    emitToken(stream, TokenType::GE, ">=", startLine, startCol);
                } else {
                    emitToken(stream, TokenType::GT, ">", startLine, startCol);
                }
                break;

            case '&':
                advance();
                if (next == '&') {
                    advance();
                    emitToken(stream, TokenType::OP_AND, "&&", startLine, startCol);
                } else {
                    errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, startCol,
                                        "invalid single '&' operator; use '&&' or 'and'");
                    skipLineOnError();
                }
                break;

            case '|':
                advance();
                if (next == '|') {
                    advance();
                    emitToken(stream, TokenType::OP_OR, "||", startLine, startCol);
                } else {
                    errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, startCol,
                                        "invalid single '|' operator; use '||' or 'or'");
                    skipLineOnError();
                }
                break;

            case '.':
                if (std::isdigit(static_cast<unsigned char>(next))) {
                    std::string badFloat;
                    badFloat.push_back(advance()); // '.'
                    while (!isAtEnd() &&
                           (std::isdigit(static_cast<unsigned char>(peek())) || peek() == '.')) {
                        badFloat.push_back(advance());
                    }
                    errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, startCol,
                                        "malformed float literal '" + badFloat +
                                        "': missing digits before decimal point");
                    skipLineOnError();
                } else {
                    advance();
                    emitToken(stream, TokenType::DOT, ".", startLine, startCol);
                }
                break;

            case '[':
                advance();
                emitToken(stream, TokenType::LBRACKET, "[", startLine, startCol);
                break;

            case ']':
                advance();
                emitToken(stream, TokenType::RBRACKET, "]", startLine, startCol);
                break;

            case '{':
                advance();
                emitToken(stream, TokenType::LBRACE, "{", startLine, startCol);
                break;

            case '}':
                advance();
                emitToken(stream, TokenType::RBRACE, "}", startLine, startCol);
                break;

            case '(':
                advance();
                emitToken(stream, TokenType::LPAREN, "(", startLine, startCol);
                break;

            case ')':
                advance();
                emitToken(stream, TokenType::RPAREN, ")", startLine, startCol);
                break;

            case ';':
                advance();
                emitToken(stream, TokenType::SEMICOLON, ";", startLine, startCol);
                break;

            case ',':
                advance();
                emitToken(stream, TokenType::COMMA, ",", startLine, startCol);
                break;

            case ':':
                advance();
                emitToken(stream, TokenType::COLON, ":", startLine, startCol);
                break;

            default: {
                char bad = advance();
                std::string msg = "illegal character '";
                msg.push_back(bad);
                msg += "' in source";
                errors_.reportError(ErrorPhase::Lexer, currentFile_, startLine, startCol, msg);
                skipLineOnError();
                break;
            }
        }
    }

    // Always terminate the stream with TOKEN_EOF
    emitToken(stream, TokenType::TOKEN_EOF, "<eof>", line_, col_);
    return stream;
}

std::string Lexer::formatTokensTable(const TokenStream& stream,
                                     const std::string& sourceFileName,
                                     const ErrorList& errors) {
    std::string baseName = sourceFileName;
    size_t slash = baseName.find_last_of("/\\");
    if (slash != std::string::npos) {
        baseName = baseName.substr(slash + 1);
    }
    std::string stem = baseName;
    size_t dot = stem.find_last_of('.');
    if (dot != std::string::npos) {
        stem = stem.substr(0, dot);
    }

    std::ostringstream out;
    out << "# Citu token stream\n";
    out << "# source : " << baseName << " (via " << stem << ".prep)\n";
    out << "# format : Line:Col | Token Category | Lexeme\n";
    out << "# note   : runs of NEWLINE are collapsed into one NEWLINE token\n";
    out << "#\n";

    std::string lastFile;
    for (size_t i = 0; i < stream.size(); ++i) {
        const Token& tok = stream[i];
        if (!tok.file.empty() && tok.file != lastFile) {
            out << "# ---- file: " << tok.file << " ----\n";
            lastFile = tok.file;
        }
        std::string loc = std::to_string(tok.line) + ":" + std::to_string(tok.column);
        out << std::left << std::setw(8) << loc << "| "
            << std::left << std::setw(13) << tokenTypeToString(tok.type) << "| "
            << tok.lexeme << "\n";
    }

    out << "#\n";
    out << "# total: " << stream.size() << " tokens ("
        << errors.errorCount() << " errors)\n";
    return out.str();
}

bool Lexer::writeTokensFile(const TokenStream& stream,
                            const std::string& sourceFileName,
                            const std::string& outputPath,
                            ErrorList& errors) {
    std::ofstream out(outputPath);
    if (!out.is_open()) {
        errors.reportError(ErrorPhase::Lexer, outputPath, 1, 1,
                           "unable to write token stream file '" + outputPath + "'");
        return false;
    }
    out << formatTokensTable(stream, sourceFileName, errors);
    return true;
}

} // namespace citu

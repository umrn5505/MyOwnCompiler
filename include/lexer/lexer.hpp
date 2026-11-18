#ifndef CITU_LEXER_HPP
#define CITU_LEXER_HPP

#include "../common/error_reporter.hpp"
#include "../common/token.hpp"
#include <string>

namespace citu {

class Lexer {
private:
    std::string source_;
    std::string rootFile_;
    std::string currentFile_;
    size_t      pos_;
    int         line_;
    int         col_;
    bool        atLineStart_;
    bool        hasTokensOnLine_;
    KeywordMap  keywords_;
    ErrorList&  errors_;

    bool isAtEnd() const;
    char peek() const;
    char peekNext() const;
    char advance();

    bool tryConsumeLineDirective();
    void skipLineOnError();

    void scanIdentifierOrKeyword(TokenStream& stream, int startLine, int startCol);
    void scanNumber(TokenStream& stream, int startLine, int startCol);
    void scanStringLiteral(TokenStream& stream, int startLine, int startCol);
    void scanCharLiteral(TokenStream& stream, int startLine, int startCol);
    void emitToken(TokenStream& stream, TokenType type, const std::string& lexeme,
                   int startLine, int startCol);

    static bool isValidEscapeChar(char c);

public:
    Lexer(const std::string& preprocessedSource,
          const std::string& sourceFileName,
          ErrorList& errors);

    TokenStream tokenize();

    const KeywordMap& keywordMap() const { return keywords_; }

    // Formats the token stream into the exact Phase 1 Specification table
    static std::string formatTokensTable(const TokenStream& stream,
                                         const std::string& sourceFileName,
                                         const ErrorList& errors);

    // Writes the formatted token table to <outputPath> (.tokens)
    static bool writeTokensFile(const TokenStream& stream,
                                const std::string& sourceFileName,
                                const std::string& outputPath,
                                ErrorList& errors);
};

} // namespace citu

#endif // CITU_LEXER_HPP

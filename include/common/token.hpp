#ifndef CITU_TOKEN_HPP
#define CITU_TOKEN_HPP

#include "error_reporter.hpp"
#include <cstddef>
#include <cstdint>
#include <string>

namespace citu {

enum class TokenType {
    // Primitive Data Types
    KW_INT,
    KW_FLOAT,
    KW_CHAR,
    KW_BOOL,
    KW_STRING,
    KW_VOID,

    // Modifiers
    KW_CONST,
    KW_STATIC,
    KW_AUTO,

    // Control Flow & Loops
    KW_IF,
    KW_ELSE,
    KW_SWITCH,
    KW_CASE,
    KW_DEFAULT,
    KW_FOR,
    KW_WHILE,
    KW_BREAK,
    KW_CONTINUE,
    KW_RETURN,

    // User-Defined Types & Built-in I/O
    KW_STRUCT,
    KW_PRINT,
    KW_INPUT,

    // Identifiers & Literals
    IDENTIFIER,
    INT_LIT,
    FLOAT_LIT,
    CHAR_LIT,
    STRING_LIT,
    BOOL_LIT,

    // Arithmetic & Increment/Decrement Operators
    PLUS,
    MINUS,
    STAR,
    SLASH,
    PERCENT,
    INC,
    DEC,

    // Assignment Operators
    ASSIGN,
    PLUS_ASSIGN,
    MINUS_ASSIGN,

    // Relational & Equality Operators
    EQ,
    NEQ,
    LT,
    GT,
    LE,
    GE,

    // Logical Operators (both OP_* and Phase 1 spec names alias the same values)
    OP_AND,
    AND = OP_AND,
    OP_OR,
    OR = OP_OR,
    OP_NOT,
    NOT = OP_NOT,

    // Member & Array Accessors / Delimiters
    DOT,
    LBRACKET,
    RBRACKET,
    LBRACE,
    RBRACE,
    LPAREN,
    RPAREN,
    SEMICOLON,
    COMMA,
    COLON,

    // Line Tracking & Special Tokens
    TOKEN_NEWLINE,
    NEWLINE = TOKEN_NEWLINE,
    TOKEN_RESERVED,
    RESERVED = TOKEN_RESERVED,
    TOKEN_EOF,
    END_OF_FILE = TOKEN_EOF,
    TOKEN_ERROR,
    ERROR = TOKEN_ERROR
};

// Converts TokenType to its canonical Phase 1 Specification string for .tokens output
inline const char* tokenTypeToString(TokenType type) {
    switch (type) {
        case TokenType::KW_INT:         return "KW_INT";
        case TokenType::KW_FLOAT:       return "KW_FLOAT";
        case TokenType::KW_CHAR:        return "KW_CHAR";
        case TokenType::KW_BOOL:        return "KW_BOOL";
        case TokenType::KW_STRING:      return "KW_STRING";
        case TokenType::KW_VOID:        return "KW_VOID";
        case TokenType::KW_CONST:       return "KW_CONST";
        case TokenType::KW_STATIC:      return "KW_STATIC";
        case TokenType::KW_AUTO:        return "KW_AUTO";
        case TokenType::KW_IF:          return "KW_IF";
        case TokenType::KW_ELSE:        return "KW_ELSE";
        case TokenType::KW_SWITCH:      return "KW_SWITCH";
        case TokenType::KW_CASE:        return "KW_CASE";
        case TokenType::KW_DEFAULT:     return "KW_DEFAULT";
        case TokenType::KW_FOR:         return "KW_FOR";
        case TokenType::KW_WHILE:       return "KW_WHILE";
        case TokenType::KW_BREAK:       return "KW_BREAK";
        case TokenType::KW_CONTINUE:    return "KW_CONTINUE";
        case TokenType::KW_RETURN:      return "KW_RETURN";
        case TokenType::KW_STRUCT:      return "KW_STRUCT";
        case TokenType::KW_PRINT:       return "KW_PRINT";
        case TokenType::KW_INPUT:       return "KW_INPUT";
        case TokenType::IDENTIFIER:     return "IDENTIFIER";
        case TokenType::INT_LIT:        return "INT_LIT";
        case TokenType::FLOAT_LIT:      return "FLOAT_LIT";
        case TokenType::CHAR_LIT:       return "CHAR_LIT";
        case TokenType::STRING_LIT:     return "STRING_LIT";
        case TokenType::BOOL_LIT:       return "BOOL_LIT";
        case TokenType::PLUS:           return "PLUS";
        case TokenType::MINUS:          return "MINUS";
        case TokenType::STAR:           return "STAR";
        case TokenType::SLASH:          return "SLASH";
        case TokenType::PERCENT:        return "PERCENT";
        case TokenType::INC:            return "INC";
        case TokenType::DEC:            return "DEC";
        case TokenType::ASSIGN:         return "ASSIGN";
        case TokenType::PLUS_ASSIGN:    return "PLUS_ASSIGN";
        case TokenType::MINUS_ASSIGN:   return "MINUS_ASSIGN";
        case TokenType::EQ:             return "EQ";
        case TokenType::NEQ:            return "NEQ";
        case TokenType::LT:             return "LT";
        case TokenType::GT:             return "GT";
        case TokenType::LE:             return "LE";
        case TokenType::GE:             return "GE";
        case TokenType::OP_AND:         return "AND";
        case TokenType::OP_OR:          return "OR";
        case TokenType::OP_NOT:         return "NOT";
        case TokenType::DOT:            return "DOT";
        case TokenType::LBRACKET:       return "LBRACKET";
        case TokenType::RBRACKET:       return "RBRACKET";
        case TokenType::LBRACE:         return "LBRACE";
        case TokenType::RBRACE:         return "RBRACE";
        case TokenType::LPAREN:         return "LPAREN";
        case TokenType::RPAREN:         return "RPAREN";
        case TokenType::SEMICOLON:      return "SEMICOLON";
        case TokenType::COMMA:          return "COMMA";
        case TokenType::COLON:          return "COLON";
        case TokenType::TOKEN_NEWLINE:  return "NEWLINE";
        case TokenType::TOKEN_RESERVED: return "RESERVED";
        case TokenType::TOKEN_EOF:      return "END_OF_FILE";
        case TokenType::TOKEN_ERROR:    return "ERROR";
    }
    return "UNKNOWN";
}

struct Token {
    TokenType   type;
    std::string lexeme;
    std::string file;
    int         line;
    int         column;

    Token()
        : type(TokenType::TOKEN_EOF), lexeme(""), file(""), line(1), column(1) {}

    Token(TokenType t, const std::string& lex, const std::string& f, int ln, int col)
        : type(t), lexeme(lex), file(f), line(ln), column(col) {}
};

// ============================================================================
// Custom Keyword Lookup Hash Table (Separate Chaining + FNV-1a Hash)
// ============================================================================
class KeywordMap {
public:
    static constexpr size_t BUCKET_COUNT = 64;

private:
    struct Entry {
        std::string key;
        TokenType   value;
        Entry*      next;
        Entry(const std::string& k, TokenType v, Entry* n)
            : key(k), value(v), next(n) {}
    };

    Entry* buckets_[BUCKET_COUNT];
    size_t size_;

public:
    static uint32_t hashString(const std::string& str) {
        uint32_t hash = 2166136261u; // FNV-1a offset basis
        for (unsigned char c : str) {
            hash ^= static_cast<uint32_t>(c);
            hash *= 16777619u;       // FNV-1a prime
        }
        return hash;
    }

    KeywordMap() : size_(0) {
        for (size_t i = 0; i < BUCKET_COUNT; ++i) {
            buckets_[i] = nullptr;
        }
        populateDefaultKeywords();
    }

    ~KeywordMap() {
        clear();
    }

    KeywordMap(const KeywordMap& other) : size_(0) {
        for (size_t i = 0; i < BUCKET_COUNT; ++i) {
            buckets_[i] = nullptr;
        }
        for (size_t i = 0; i < BUCKET_COUNT; ++i) {
            for (Entry* e = other.buckets_[i]; e != nullptr; e = e->next) {
                insert(e->key, e->value);
            }
        }
    }

    KeywordMap& operator=(const KeywordMap& other) {
        if (this != &other) {
            clear();
            for (size_t i = 0; i < BUCKET_COUNT; ++i) {
                for (Entry* e = other.buckets_[i]; e != nullptr; e = e->next) {
                    insert(e->key, e->value);
                }
            }
        }
        return *this;
    }

    void clear() {
        for (size_t i = 0; i < BUCKET_COUNT; ++i) {
            Entry* curr = buckets_[i];
            while (curr != nullptr) {
                Entry* next = curr->next;
                delete curr;
                curr = next;
            }
            buckets_[i] = nullptr;
        }
        size_ = 0;
    }

    void insert(const std::string& key, TokenType type) {
        size_t idx = hashString(key) & (BUCKET_COUNT - 1);
        for (Entry* curr = buckets_[idx]; curr != nullptr; curr = curr->next) {
            if (curr->key == key) {
                curr->value = type;
                return;
            }
        }
        buckets_[idx] = new Entry(key, type, buckets_[idx]);
        ++size_;
    }

    bool lookup(const std::string& key, TokenType& outType) const {
        size_t idx = hashString(key) & (BUCKET_COUNT - 1);
        for (Entry* curr = buckets_[idx]; curr != nullptr; curr = curr->next) {
            if (curr->key == key) {
                outType = curr->value;
                return true;
            }
        }
        return false;
    }

    TokenType classifyIdentifier(const std::string& lexeme) const {
        TokenType t = TokenType::IDENTIFIER;
        if (lookup(lexeme, t)) {
            return t;
        }
        return TokenType::IDENTIFIER;
    }

    size_t size() const { return size_; }

    size_t bucketChainLength(size_t bucketIdx) const {
        if (bucketIdx >= BUCKET_COUNT) return 0;
        size_t len = 0;
        for (Entry* curr = buckets_[bucketIdx]; curr != nullptr; curr = curr->next) {
            ++len;
        }
        return len;
    }

private:
    void populateDefaultKeywords() {
        // Primitive data types (6)
        insert("int",      TokenType::KW_INT);
        insert("float",    TokenType::KW_FLOAT);
        insert("char",     TokenType::KW_CHAR);
        insert("bool",     TokenType::KW_BOOL);
        insert("string",   TokenType::KW_STRING);
        insert("void",     TokenType::KW_VOID);

        // Modifiers (3)
        insert("const",    TokenType::KW_CONST);
        insert("static",   TokenType::KW_STATIC);
        insert("auto",     TokenType::KW_AUTO);

        // Control flow (5)
        insert("if",       TokenType::KW_IF);
        insert("else",     TokenType::KW_ELSE);
        insert("switch",   TokenType::KW_SWITCH);
        insert("case",     TokenType::KW_CASE);
        insert("default",  TokenType::KW_DEFAULT);

        // Loops & jumps (5)
        insert("for",      TokenType::KW_FOR);
        insert("while",    TokenType::KW_WHILE);
        insert("break",    TokenType::KW_BREAK);
        insert("continue", TokenType::KW_CONTINUE);
        insert("return",   TokenType::KW_RETURN);

        // User-defined types & built-in I/O (3)
        insert("struct",   TokenType::KW_STRUCT);
        insert("print",    TokenType::KW_PRINT);
        insert("input",    TokenType::KW_INPUT);

        // Boolean literals & logical word aliases (5)
        insert("true",     TokenType::BOOL_LIT);
        insert("false",    TokenType::BOOL_LIT);
        insert("and",      TokenType::OP_AND);
        insert("or",       TokenType::OP_OR);
        insert("not",      TokenType::OP_NOT);

        // Excluded C++ reserved words (2)
        insert("class",    TokenType::TOKEN_RESERVED);
        insert("do",       TokenType::TOKEN_RESERVED);
    }
};

// ============================================================================
// Custom TokenStream Container (Doubly-Linked List + Resizable Index Buffer)
// Designed for Phase 3 Parser LL(1) / LL(2) Cursor Navigation
// ============================================================================
class TokenStream {
private:
    struct Node {
        Token token;
        Node* prev;
        Node* next;
        explicit Node(const Token& t) : token(t), prev(nullptr), next(nullptr) {}
    };

    Node*   head_;
    Node*   tail_;
    Node**  indexBuffer_;
    size_t  size_;
    size_t  capacity_;
    size_t  cursor_;
    Token   fallbackEof_;

    void ensureCapacity(size_t needed) {
        if (needed <= capacity_) return;
        size_t newCap = (capacity_ == 0) ? 64 : capacity_ * 2;
        while (newCap < needed) {
            newCap *= 2;
        }
        Node** newBuf = new Node*[newCap];
        for (size_t i = 0; i < size_; ++i) {
            newBuf[i] = indexBuffer_[i];
        }
        delete[] indexBuffer_;
        indexBuffer_ = newBuf;
        capacity_ = newCap;
    }

public:
    TokenStream()
        : head_(nullptr),
          tail_(nullptr),
          indexBuffer_(nullptr),
          size_(0),
          capacity_(0),
          cursor_(0),
          fallbackEof_(TokenType::TOKEN_EOF, "<eof>", "", 1, 1) {}

    ~TokenStream() {
        clear();
        delete[] indexBuffer_;
    }

    TokenStream(const TokenStream& other)
        : head_(nullptr),
          tail_(nullptr),
          indexBuffer_(nullptr),
          size_(0),
          capacity_(0),
          cursor_(0),
          fallbackEof_(other.fallbackEof_) {
        for (size_t i = 0; i < other.size_; ++i) {
            push(other[i]);
        }
        cursor_ = other.cursor_;
    }

    TokenStream& operator=(const TokenStream& other) {
        if (this != &other) {
            clear();
            fallbackEof_ = other.fallbackEof_;
            for (size_t i = 0; i < other.size_; ++i) {
                push(other[i]);
            }
            cursor_ = other.cursor_;
        }
        return *this;
    }

    void clear() {
        Node* curr = head_;
        while (curr != nullptr) {
            Node* next = curr->next;
            delete curr;
            curr = next;
        }
        head_ = nullptr;
        tail_ = nullptr;
        size_ = 0;
        cursor_ = 0;
    }

    void push(const Token& tok) {
        ensureCapacity(size_ + 1);
        Node* node = new Node(tok);
        node->prev = tail_;
        if (tail_ != nullptr) {
            tail_->next = node;
        } else {
            head_ = node;
        }
        tail_ = node;
        indexBuffer_[size_] = node;
        ++size_;
        if (tok.type == TokenType::TOKEN_EOF) {
            fallbackEof_ = tok;
        }
    }

    size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    size_t cursor() const { return cursor_; }
    void reset() { cursor_ = 0; }

    const Token& operator[](size_t index) const {
        if (index < size_) {
            return indexBuffer_[index]->token;
        }
        return fallbackEof_;
    }

    // ---- Phase 3 Parser Navigation Contract ----

    const Token& peek() const {
        if (cursor_ < size_) {
            return indexBuffer_[cursor_]->token;
        }
        return fallbackEof_;
    }

    const Token& peekNext() const {
        if (cursor_ + 1 < size_) {
            return indexBuffer_[cursor_ + 1]->token;
        }
        return fallbackEof_;
    }

    const Token& previous() const {
        if (cursor_ > 0 && cursor_ - 1 < size_) {
            return indexBuffer_[cursor_ - 1]->token;
        }
        return peek();
    }

    bool isAtEnd() const {
        return peek().type == TokenType::TOKEN_EOF;
    }

    const Token& advance() {
        if (!isAtEnd() && cursor_ < size_) {
            ++cursor_;
        }
        return previous();
    }

    bool check(TokenType type) const {
        if (isAtEnd()) {
            return type == TokenType::TOKEN_EOF;
        }
        return peek().type == type;
    }

    bool match(TokenType type) {
        if (check(type)) {
            advance();
            return true;
        }
        return false;
    }

    bool expect(TokenType type, const std::string& message, ErrorList& errors) {
        if (check(type)) {
            advance();
            return true;
        }
        const Token& tok = peek();
        errors.reportError(ErrorPhase::Parser, tok.file, tok.line, tok.column, message);
        return false;
    }
};

} // namespace citu

#endif // CITU_TOKEN_HPP

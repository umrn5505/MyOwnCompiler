#ifndef CITU_ERROR_REPORTER_HPP
#define CITU_ERROR_REPORTER_HPP

#include <iostream>
#include <sstream>
#include <string>

namespace citu {

enum class ErrorPhase {
    Preprocessor,
    Lexer,
    Parser,
    Semantic
};

enum class ErrorSeverity {
    Warning,
    Error
};

inline const char* phaseToString(ErrorPhase phase) {
    switch (phase) {
        case ErrorPhase::Preprocessor: return "Preprocessor";
        case ErrorPhase::Lexer:        return "Lexer";
        case ErrorPhase::Parser:       return "Parser";
        case ErrorPhase::Semantic:     return "Semantic";
    }
    return "Unknown";
}

inline const char* severityToString(ErrorSeverity severity) {
    switch (severity) {
        case ErrorSeverity::Warning: return "warning";
        case ErrorSeverity::Error:   return "error";
    }
    return "error";
}

struct CompilerError {
    ErrorPhase    phase;
    ErrorSeverity severity;
    std::string   file;
    int           line;
    int           column;
    std::string   message;

    std::string format() const {
        std::ostringstream oss;
        if (!file.empty()) {
            oss << file << ":";
        }
        oss << line << ":" << column << ": "
            << severityToString(severity) << " [" << phaseToString(phase) << "]: "
            << message;
        return oss.str();
    }
};

// Custom dynamically-allocated singly-linked & indexed diagnostic collector
class ErrorList {
private:
    struct Node {
        CompilerError data;
        Node*         next;
        explicit Node(const CompilerError& err) : data(err), next(nullptr) {}
    };

    Node*  head_;
    Node*  tail_;
    size_t count_;
    size_t errorCount_;
    size_t warningCount_;

public:
    ErrorList()
        : head_(nullptr), tail_(nullptr), count_(0), errorCount_(0), warningCount_(0) {}

    ~ErrorList() {
        clear();
    }

    ErrorList(const ErrorList& other)
        : head_(nullptr), tail_(nullptr), count_(0), errorCount_(0), warningCount_(0) {
        for (Node* curr = other.head_; curr != nullptr; curr = curr->next) {
             push(curr->data);
        }
    }

    ErrorList& operator=(const ErrorList& other) {
        if (this != &other) {
            clear();
            for (Node* curr = other.head_; curr != nullptr; curr = curr->next) {
                push(curr->data);
            }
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
        count_ = 0;
        errorCount_ = 0;
        warningCount_ = 0;
    }

    void push(const CompilerError& err) {
        Node* node = new Node(err);
        if (tail_ == nullptr) {
            head_ = tail_ = node;
        } else {
            tail_->next = node;
            tail_ = node;
        }
        ++count_;
        if (err.severity == ErrorSeverity::Error) {
            ++errorCount_;
        } else {
            ++warningCount_;
        }
    }

    void report(ErrorPhase phase, ErrorSeverity severity,
                const std::string& file, int line, int column,
                const std::string& message) {
        push(CompilerError{phase, severity, file, line, column, message});
    }

    void reportError(ErrorPhase phase, const std::string& file,
                     int line, int column, const std::string& message) {
        report(phase, ErrorSeverity::Error, file, line, column, message);
    }

    void reportWarning(ErrorPhase phase, const std::string& file,
                       int line, int column, const std::string& message) {
        report(phase, ErrorSeverity::Warning, file, line, column, message);
    }

    void reportSemanticError(const std::string& file, int line, int column,
                             const std::string& message) {
        report(ErrorPhase::Semantic, ErrorSeverity::Error, file, line, column, message);
    }

    void reportSemanticWarning(const std::string& file, int line, int column,
                               const std::string& message) {
        report(ErrorPhase::Semantic, ErrorSeverity::Warning, file, line, column, message);
    }

    bool hasErrors() const { return errorCount_ > 0; }
    size_t size() const { return count_; }
    size_t errorCount() const { return errorCount_; }
    size_t warningCount() const { return warningCount_; }

    const CompilerError& at(size_t index) const {
        Node* curr = head_;
        size_t i = 0;
        while (curr != nullptr && i < index) {
            curr = curr->next;
            ++i;
        }
        return curr->data;
    }

    void printAll(std::ostream& out = std::cerr) const {
        for (Node* curr = head_; curr != nullptr; curr = curr->next) {
            out << curr->data.format() << "\n";
        }
    }
};

} // namespace citu

#endif // CITU_ERROR_REPORTER_HPP

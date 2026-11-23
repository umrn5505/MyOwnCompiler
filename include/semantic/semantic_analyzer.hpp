#ifndef CITU_SEMANTIC_ANALYZER_HPP
#define CITU_SEMANTIC_ANALYZER_HPP

#include "../common/error_reporter.hpp"
#include "../parser/ast.hpp"
#include "symbol_table.hpp"
#include <string>

namespace citu {

// ============================================================================
// SemanticAnalyzer — Implements ASTVisitor
// Sub-Phase 4.1: Scope Table Push/Pop & Symbol Registration
// Sub-Phase 4.2: Type Resolution, Expressions, Assignments & 'auto' Inference
// ============================================================================
class SemanticAnalyzer : public ASTVisitor {
private:
    SymbolTable symtab_;
    ErrorList&  errors_;
    std::string rootFile_;
    bool        suppressNextBlockScope_; // True when FunctionDecl or ForStmt already opened the scope

    void visitBlockSharedScope(BlockNode& block);
    std::string fileForNode(const ASTNode& node) const;
    static std::string buildFunctionSignature(const FunctionDeclNode& fn);

    // ---- Sub-Phase 4.2 Type Resolution & Compatibility Helpers ----
    static bool isErrorType(const std::string& t);
    static bool isPrimitiveType(const std::string& t);
    static bool isNumericType(const std::string& t);
    static std::string promoteNumericTypes(const std::string& lhs, const std::string& rhs);
    static bool isAssignmentCompatible(const std::string& targetType, const std::string& valueType);
    static bool isEqualityComparable(const std::string& lhs, const std::string& rhs);
    bool isKnownTypeName(const std::string& typeName) const;

public:
    SemanticAnalyzer(ErrorList& errors, const std::string& rootFileName = "");
    ~SemanticAnalyzer() override = default;

    // Run semantic analysis on the root ProgramNode
    void analyze(ProgramNode* program);

    SymbolTable& symbolTable() { return symtab_; }
    const SymbolTable& symbolTable() const { return symtab_; }

    // ---- ASTVisitor Interface Implementations ----
    void visit(ProgramNode& node) override;
    void visit(PreprocessorDirectiveNode& node) override;
    void visit(StructDeclNode& node) override;
    void visit(ParamNode& node) override;
    void visit(FunctionDeclNode& node) override;
    void visit(BlockNode& node) override;
    void visit(VarDeclNode& node) override;
    void visit(ArrayDeclNode& node) override;
    void visit(AssignStmtNode& node) override;
    void visit(IfStmtNode& node) override;
    void visit(WhileStmtNode& node) override;
    void visit(ForStmtNode& node) override;
    void visit(CaseNode& node) override;
    void visit(SwitchStmtNode& node) override;
    void visit(ReturnStmtNode& node) override;
    void visit(BreakStmtNode& node) override;
    void visit(ContinueStmtNode& node) override;
    void visit(IOStmtNode& node) override;
    void visit(FuncCallNode& node) override;
    void visit(LValueNode& node) override;
    void visit(BinaryExprNode& node) override;
    void visit(UnaryExprNode& node) override;
    void visit(LiteralNode& node) override;
    void visit(IdentifierExprNode& node) override;
    void visit(ArrayAccessExprNode& node) override;
    void visit(MemberAccessExprNode& node) override;
};

} // namespace citu

#endif // CITU_SEMANTIC_ANALYZER_HPP

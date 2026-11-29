#ifndef CITU_IR_GENERATOR_HPP
#define CITU_IR_GENERATOR_HPP

#include "../common/error_reporter.hpp"
#include "../common/node_list.hpp"
#include "../parser/ast.hpp"
#include "../semantic/symbol_table.hpp"
#include "cfg.hpp"
#include <string>

namespace citu {

// ============================================================================
// IRGenerator — Direct CFG & Three-Address Code Generator (ASTVisitor)
// Sub-Phase 5.1: CFG Core, Temporary Allocator, and Linear Math / Assignments
// Sub-Phase 5.2: Dynamic CFG Wiring, Branching, Loops & Short-Circuit Logic
// ============================================================================
class IRGenerator : public ASTVisitor {
private:
    const SymbolTable*    symtab_;
    ErrorList&            errors_;
    IRProgram             program_;
    CFG*                  currentCFG_;
    BasicBlock*           currentBlock_;
    int                   nextTempId_;
    std::string           lastExprResult_;
    NodeList<BasicBlock*> breakTargets_;
    NodeList<BasicBlock*> continueTargets_;

    std::string newTemp();
    std::string evalExpr(ExprNode* expr);
    void emitShortCircuitAnd(BinaryExprNode& node);
    void emitShortCircuitOr(BinaryExprNode& node);

public:
    IRGenerator(const SymbolTable* symtab, ErrorList& errors);
    ~IRGenerator() override = default;

    // Generate CFG + TAC for the entire ProgramNode
    void generate(ProgramNode* program);

    const IRProgram& program() const { return program_; }
    IRProgram& program() { return program_; }
    const SymbolTable* symbolTable() const { return symtab_; }
    ErrorList& errors() { return errors_; }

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

#endif // CITU_IR_GENERATOR_HPP

#ifndef CITU_AST_HPP
#define CITU_AST_HPP

#include "../common/error_reporter.hpp"
#include "../common/node_list.hpp"
#include "../common/token.hpp"
#include <string>

namespace citu {

// Forward declaration for Phase 4 Scoped Symbol Table binding
struct SymbolEntry;
class ASTVisitor;

// ============================================================================
// Base Polymorphic ASTNode (Designed with Forward-Pass Metadata Slots)
// ============================================================================
struct ASTNode {
    std::string file;
    int         line;
    int         column;

    // ---- Reserved Metadata Slots for Forward Passes (Phases 4, 5, 6, 7) ----
    std::string  resolvedType;   // Phase 4 Semantic Analyzer: evaluated type ("int", "float", "Item")
    int          scopeId;        // Phase 4 Scoped Symbol Table: enclosing scope ID (-1 until bound)
    bool         isConstantExpr; // Phase 6 Optimizer: true if evaluable at compile time
    std::string  constValText;   // Phase 6 Optimizer: folded constant literal representation
    SymbolEntry* symbol;         // Phase 4/5: pointer to resolved SymbolEntry in SymbolTable

    ASTNode(const std::string& srcFile = "", int ln = 0, int col = 0)
        : file(srcFile),
          line(ln),
          column(col),
          resolvedType(""),
          scopeId(-1),
          isConstantExpr(false),
          constValText(""),
          symbol(nullptr) {}

    virtual ~ASTNode() = default;

    ASTNode(const ASTNode&) = delete;
    ASTNode& operator=(const ASTNode&) = delete;

    // Pure virtual Visitor Pattern hook for forward passes (Phase 4, 5, 6, AST Printer)
    virtual void accept(ASTVisitor& visitor) = 0;
};

// Base class for all Expression AST nodes
struct ExprNode : public ASTNode {
    ExprNode(const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col) {}
};

// ============================================================================
// Expression AST Nodes
// ============================================================================

enum class LiteralKind {
    Int,
    Float,
    Char,
    String,
    Bool
};

struct LiteralNode : public ExprNode {
    LiteralKind kind;
    std::string valueText;

    LiteralNode(LiteralKind k, const std::string& val,
                const std::string& srcFile = "", int ln = 0, int col = 0)
        : ExprNode(srcFile, ln, col), kind(k), valueText(val) {}

    void accept(ASTVisitor& visitor) override;
};

struct IdentifierExprNode : public ExprNode {
    std::string name;

    IdentifierExprNode(const std::string& idName,
                       const std::string& srcFile = "", int ln = 0, int col = 0)
        : ExprNode(srcFile, ln, col), name(idName) {}

    void accept(ASTVisitor& visitor) override;
};

struct BinaryExprNode : public ExprNode {
    std::string op;
    ExprNode*   left;
    ExprNode*   right;

    BinaryExprNode(const std::string& oper, ExprNode* lhs, ExprNode* rhs,
                   const std::string& srcFile = "", int ln = 0, int col = 0)
        : ExprNode(srcFile, ln, col), op(oper), left(lhs), right(rhs) {}

    ~BinaryExprNode() override {
        delete left;
        delete right;
    }

    void accept(ASTVisitor& visitor) override;
};

struct UnaryExprNode : public ExprNode {
    std::string op;
    ExprNode*   operand;

    UnaryExprNode(const std::string& oper, ExprNode* expr,
                  const std::string& srcFile = "", int ln = 0, int col = 0)
        : ExprNode(srcFile, ln, col), op(oper), operand(expr) {}

    ~UnaryExprNode() override {
        delete operand;
    }

    void accept(ASTVisitor& visitor) override;
};

struct ArrayAccessExprNode : public ExprNode {
    std::string         arrayName;
    NodeList<ExprNode*> indices;

    ArrayAccessExprNode(const std::string& arrName,
                        const std::string& srcFile = "", int ln = 0, int col = 0)
        : ExprNode(srcFile, ln, col), arrayName(arrName), indices() {}

    ~ArrayAccessExprNode() override {
        deleteAllNodes(indices);
    }

    void accept(ASTVisitor& visitor) override;
};

struct MemberAccessExprNode : public ExprNode {
    ExprNode*   object;
    std::string memberName;

    MemberAccessExprNode(ExprNode* obj, const std::string& member,
                         const std::string& srcFile = "", int ln = 0, int col = 0)
        : ExprNode(srcFile, ln, col), object(obj), memberName(member) {}

    ~MemberAccessExprNode() override {
        delete object;
    }

    void accept(ASTVisitor& visitor) override;
};

struct FuncCallNode : public ExprNode {
    std::string         calleeName;
    NodeList<ExprNode*> args;
    bool                isStatement; // true when used as a standalone FuncCallStmt

    FuncCallNode(const std::string& callee, bool asStmt = false,
                 const std::string& srcFile = "", int ln = 0, int col = 0)
        : ExprNode(srcFile, ln, col), calleeName(callee), args(), isStatement(asStmt) {}

    ~FuncCallNode() override {
        deleteAllNodes(args);
    }

    void accept(ASTVisitor& visitor) override;
};

// ============================================================================
// LValue Node (Variables, Multidimensional Array Elements, Struct Member Access)
// ============================================================================
struct LValueNode : public ExprNode {
    std::string           baseName;
    NodeList<ExprNode*>   indices;     // N-D array index expressions (e.g. grid[r][c])
    NodeList<std::string> memberChain; // Dot member access chain (e.g. laptop.price)

    LValueNode(const std::string& name,
               const std::string& srcFile = "", int ln = 0, int col = 0)
        : ExprNode(srcFile, ln, col), baseName(name), indices(), memberChain() {}

    ~LValueNode() override {
        deleteAllNodes(indices);
    }

    bool isArrayAccess() const { return !indices.empty(); }
    bool isMemberAccess() const { return !memberChain.empty(); }

    void accept(ASTVisitor& visitor) override;
};

// ============================================================================
// Statement & Declaration AST Nodes
// ============================================================================

struct BlockNode : public ASTNode {
    NodeList<ASTNode*> statements;

    BlockNode(const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col), statements() {}

    ~BlockNode() override {
        deleteAllNodes(statements);
    }

    void accept(ASTVisitor& visitor) override;
};

struct VarDeclNode : public ASTNode {
    bool        isStatic;
    bool        isConst;
    bool        isAuto;
    std::string typeName;    // "int", "float", "Item", or "auto"
    std::string name;
    ExprNode*   initializer; // required when isConst or isAuto is true

    VarDeclNode(const std::string& type, const std::string& varName,
                ExprNode* init = nullptr,
                bool stat = false, bool cst = false, bool aut = false,
                const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col),
          isStatic(stat),
          isConst(cst),
          isAuto(aut),
          typeName(type),
          name(varName),
          initializer(init) {}

    ~VarDeclNode() override {
        delete initializer;
    }

    void accept(ASTVisitor& visitor) override;
};

struct ArrayDeclNode : public ASTNode {
    bool          isStatic;
    std::string   typeName;
    std::string   name;
    NodeList<int> dims; // Compile-time fixed dimensions (e.g. {2, 3} for int grid[2][3])

    ArrayDeclNode(const std::string& type, const std::string& arrName,
                  bool stat = false,
                  const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col),
          isStatic(stat),
          typeName(type),
          name(arrName),
          dims() {}

    void accept(ASTVisitor& visitor) override;
};

struct AssignStmtNode : public ASTNode {
    LValueNode* target;
    std::string op;       // "=", "+=", "-=", "++", "--"
    ExprNode*   value;    // nullptr for "++" / "--"
    bool        isPrefix; // true for ++i / --i, false for i++ / i-- or =

    AssignStmtNode(LValueNode* tgt, const std::string& oper,
                   ExprNode* val = nullptr, bool prefix = false,
                   const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col),
          target(tgt),
          op(oper),
          value(val),
          isPrefix(prefix) {}

    ~AssignStmtNode() override {
        delete target;
        delete value;
    }

    void accept(ASTVisitor& visitor) override;
};

struct ElseIfBranch {
    ExprNode*  condition;
    BlockNode* block;
    int        line;
    int        column;

    ElseIfBranch(ExprNode* cond, BlockNode* blk, int ln = 0, int col = 0)
        : condition(cond), block(blk), line(ln), column(col) {}

    ~ElseIfBranch() {
        delete condition;
        delete block;
    }
};

struct IfStmtNode : public ASTNode {
    ExprNode*               condition;
    BlockNode*              thenBlock;
    NodeList<ElseIfBranch*> elseIfBranches;
    BlockNode*              elseBlock; // nullptr if no else branch

    IfStmtNode(ExprNode* cond, BlockNode* thenBlk,
               const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col),
          condition(cond),
          thenBlock(thenBlk),
          elseIfBranches(),
          elseBlock(nullptr) {}

    ~IfStmtNode() override {
        delete condition;
        delete thenBlock;
        deleteAllNodes(elseIfBranches);
        delete elseBlock;
    }

    void accept(ASTVisitor& visitor) override;
};

struct WhileStmtNode : public ASTNode {
    ExprNode*  condition;
    BlockNode* body;

    WhileStmtNode(ExprNode* cond, BlockNode* blk,
                  const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col), condition(cond), body(blk) {}

    ~WhileStmtNode() override {
        delete condition;
        delete body;
    }

    void accept(ASTVisitor& visitor) override;
};

struct ForStmtNode : public ASTNode {
    ASTNode*        initStmt;   // VarDeclNode*, AssignStmtNode*, or nullptr
    ExprNode*       condition;  // ExprNode* or nullptr
    AssignStmtNode* updateStmt; // AssignStmtNode* or nullptr
    BlockNode*      body;

    ForStmtNode(ASTNode* init, ExprNode* cond, AssignStmtNode* upd, BlockNode* blk,
                const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col),
          initStmt(init),
          condition(cond),
          updateStmt(upd),
          body(blk) {}

    ~ForStmtNode() override {
        delete initStmt;
        delete condition;
        delete updateStmt;
        delete body;
    }

    void accept(ASTVisitor& visitor) override;
};

struct CaseNode : public ASTNode {
    std::string labelText; // e.g. "'A'", "1", "-5"
    BlockNode*  body;

    CaseNode(const std::string& lbl, BlockNode* blk,
             const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col), labelText(lbl), body(blk) {}

    ~CaseNode() override {
        delete body;
    }

    void accept(ASTVisitor& visitor) override;
};

struct SwitchStmtNode : public ASTNode {
    ExprNode*           condition;
    NodeList<CaseNode*> cases;
    BlockNode*          defaultBlock; // nullptr if no default clause

    SwitchStmtNode(ExprNode* cond,
                   const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col),
          condition(cond),
          cases(),
          defaultBlock(nullptr) {}

    ~SwitchStmtNode() override {
        delete condition;
        deleteAllNodes(cases);
        delete defaultBlock;
    }

    void accept(ASTVisitor& visitor) override;
};

struct ReturnStmtNode : public ASTNode {
    ExprNode* value; // nullptr for void return;

    ReturnStmtNode(ExprNode* val = nullptr,
                   const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col), value(val) {}

    ~ReturnStmtNode() override {
        delete value;
    }

    void accept(ASTVisitor& visitor) override;
};

struct BreakStmtNode : public ASTNode {
    BreakStmtNode(const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col) {}

    void accept(ASTVisitor& visitor) override;
};

struct ContinueStmtNode : public ASTNode {
    ContinueStmtNode(const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col) {}

    void accept(ASTVisitor& visitor) override;
};

struct IOStmtNode : public ASTNode {
    bool                isPrint;     // true for print(...), false for input(lvalue)
    NodeList<ExprNode*> printArgs;   // populated when isPrint == true
    LValueNode*         inputTarget; // populated when isPrint == false

    IOStmtNode(bool printMode,
               const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col),
          isPrint(printMode),
          printArgs(),
          inputTarget(nullptr) {}

    ~IOStmtNode() override {
        deleteAllNodes(printArgs);
        delete inputTarget;
    }

    void accept(ASTVisitor& visitor) override;
};

// ============================================================================
// Top-Level Declarations & Program Root Nodes
// ============================================================================

struct PreprocessorDirectiveNode : public ASTNode {
    std::string directiveKind; // "include" or "define"
    std::string target;        // included file or macro name
    std::string replacement;   // macro body for #define

    PreprocessorDirectiveNode(const std::string& kind,
                              const std::string& tgt,
                              const std::string& rep = "",
                              const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col),
          directiveKind(kind),
          target(tgt),
          replacement(rep) {}

    void accept(ASTVisitor& visitor) override;
};

struct StructDeclNode : public ASTNode {
    std::string        name;
    NodeList<ASTNode*> members; // VarDeclNode* and ArrayDeclNode*

    StructDeclNode(const std::string& structName,
                   const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col), name(structName), members() {}

    ~StructDeclNode() override {
        deleteAllNodes(members);
    }

    void accept(ASTVisitor& visitor) override;
};

struct ParamNode : public ASTNode {
    bool          isConst;
    std::string   typeName;
    std::string   name;
    NodeList<int> arrayDims;

    ParamNode(const std::string& type, const std::string& paramName, bool cst = false,
              const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col),
          isConst(cst),
          typeName(type),
          name(paramName),
          arrayDims() {}

    void accept(ASTVisitor& visitor) override;
};

struct FunctionDeclNode : public ASTNode {
    std::string          returnType;
    std::string          name;
    NodeList<ParamNode*> params;
    BlockNode*           body;        // nullptr if prototype (e.g. void printLine(string text);)
    bool                 isPrototype;

    FunctionDeclNode(const std::string& retType, const std::string& funcName,
                     bool proto = false,
                     const std::string& srcFile = "", int ln = 0, int col = 0)
        : ASTNode(srcFile, ln, col),
          returnType(retType),
          name(funcName),
          params(),
          body(nullptr),
          isPrototype(proto) {}

    ~FunctionDeclNode() override {
        deleteAllNodes(params);
        delete body;
    }

    void accept(ASTVisitor& visitor) override;
};

struct ProgramNode : public ASTNode {
    NodeList<PreprocessorDirectiveNode*> directives;
    NodeList<ASTNode*>                   declarations;

    ProgramNode(const std::string& srcFile = "", int ln = 1, int col = 1)
        : ASTNode(srcFile, ln, col), directives(), declarations() {}

    ~ProgramNode() override {
        deleteAllNodes(directives);
        deleteAllNodes(declarations);
    }

    void accept(ASTVisitor& visitor) override;

    // Formats the AST into the exact Phase 1 Spec Section 4.3 indented format (.ast)
    std::string format(const std::string& rootFileName = "") const;

    // Writes the formatted AST to <outputPath> (.ast)
    static bool writeToFile(const ProgramNode* root,
                            const std::string& rootFileName,
                            const std::string& outputPath,
                            ErrorList& errors);
};

// ============================================================================
// ASTVisitor Interface for Forward Passes (Phases 3, 4, 5, 6)
// ============================================================================
class ASTVisitor {
public:
    virtual ~ASTVisitor() = default;

    virtual void visit(ProgramNode& node) = 0;
    virtual void visit(PreprocessorDirectiveNode& node) = 0;
    virtual void visit(StructDeclNode& node) = 0;
    virtual void visit(ParamNode& node) = 0;
    virtual void visit(FunctionDeclNode& node) = 0;
    virtual void visit(BlockNode& node) = 0;
    virtual void visit(VarDeclNode& node) = 0;
    virtual void visit(ArrayDeclNode& node) = 0;
    virtual void visit(AssignStmtNode& node) = 0;
    virtual void visit(IfStmtNode& node) = 0;
    virtual void visit(WhileStmtNode& node) = 0;
    virtual void visit(ForStmtNode& node) = 0;
    virtual void visit(CaseNode& node) = 0;
    virtual void visit(SwitchStmtNode& node) = 0;
    virtual void visit(ReturnStmtNode& node) = 0;
    virtual void visit(BreakStmtNode& node) = 0;
    virtual void visit(ContinueStmtNode& node) = 0;
    virtual void visit(IOStmtNode& node) = 0;
    virtual void visit(FuncCallNode& node) = 0;
    virtual void visit(LValueNode& node) = 0;
    virtual void visit(BinaryExprNode& node) = 0;
    virtual void visit(UnaryExprNode& node) = 0;
    virtual void visit(LiteralNode& node) = 0;
    virtual void visit(IdentifierExprNode& node) = 0;
    virtual void visit(ArrayAccessExprNode& node) = 0;
    virtual void visit(MemberAccessExprNode& node) = 0;
};

} // namespace citu

#endif // CITU_AST_HPP

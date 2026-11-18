#include "../../include/parser/ast.hpp"
#include <fstream>
#include <sstream>

namespace citu {

// ============================================================================
// Visitor Dispatch Implementations
// ============================================================================
void LiteralNode::accept(ASTVisitor& visitor)               { visitor.visit(*this); }
void IdentifierExprNode::accept(ASTVisitor& visitor)        { visitor.visit(*this); }
void BinaryExprNode::accept(ASTVisitor& visitor)            { visitor.visit(*this); }
void UnaryExprNode::accept(ASTVisitor& visitor)             { visitor.visit(*this); }
void ArrayAccessExprNode::accept(ASTVisitor& visitor)       { visitor.visit(*this); }
void MemberAccessExprNode::accept(ASTVisitor& visitor)      { visitor.visit(*this); }
void FuncCallNode::accept(ASTVisitor& visitor)              { visitor.visit(*this); }
void LValueNode::accept(ASTVisitor& visitor)                { visitor.visit(*this); }
void BlockNode::accept(ASTVisitor& visitor)                 { visitor.visit(*this); }
void VarDeclNode::accept(ASTVisitor& visitor)               { visitor.visit(*this); }
void ArrayDeclNode::accept(ASTVisitor& visitor)             { visitor.visit(*this); }
void AssignStmtNode::accept(ASTVisitor& visitor)            { visitor.visit(*this); }
void IfStmtNode::accept(ASTVisitor& visitor)                { visitor.visit(*this); }
void WhileStmtNode::accept(ASTVisitor& visitor)             { visitor.visit(*this); }
void ForStmtNode::accept(ASTVisitor& visitor)               { visitor.visit(*this); }
void CaseNode::accept(ASTVisitor& visitor)                  { visitor.visit(*this); }
void SwitchStmtNode::accept(ASTVisitor& visitor)            { visitor.visit(*this); }
void ReturnStmtNode::accept(ASTVisitor& visitor)            { visitor.visit(*this); }
void BreakStmtNode::accept(ASTVisitor& visitor)             { visitor.visit(*this); }
void ContinueStmtNode::accept(ASTVisitor& visitor)          { visitor.visit(*this); }
void IOStmtNode::accept(ASTVisitor& visitor)                { visitor.visit(*this); }
void PreprocessorDirectiveNode::accept(ASTVisitor& visitor) { visitor.visit(*this); }
void StructDeclNode::accept(ASTVisitor& visitor)            { visitor.visit(*this); }
void ParamNode::accept(ASTVisitor& visitor)                 { visitor.visit(*this); }
void FunctionDeclNode::accept(ASTVisitor& visitor)          { visitor.visit(*this); }
void ProgramNode::accept(ASTVisitor& visitor)               { visitor.visit(*this); }

// ============================================================================
// ASTPrintVisitor — Formats the AST into <filename>.ast per Phase 1 Section 4.3
// ============================================================================
namespace {

class ASTPrintVisitor : public ASTVisitor {
private:
    std::ostringstream out_;
    std::string        rootFile_;
    int                depth_;

    std::string indent() const {
        return std::string(static_cast<size_t>(depth_ * 2), ' ');
    }

    std::string formatLocation(const ASTNode& node) const {
        if (node.line <= 0) return "";
        if (!node.file.empty() && !rootFile_.empty() && node.file != rootFile_) {
            return " @" + node.file + ":" + std::to_string(node.line);
        }
        return " @" + std::to_string(node.line);
    }

    std::string formatForwardMetadata(const ASTNode& node) const {
        std::string meta;
        if (!node.resolvedType.empty()) {
            meta += " resolvedType=" + node.resolvedType;
        }
        if (node.scopeId >= 0) {
            meta += " scopeId=" + std::to_string(node.scopeId);
        }
        if (node.isConstantExpr) {
            meta += " constExpr=true";
        }
        return meta;
    }

    static std::string formatDimsList(const NodeList<int>& dims) {
        std::ostringstream oss;
        for (size_t i = 0; i < dims.size(); ++i) {
            oss << "[" << dims[i] << "]";
        }
        return oss.str();
    }

public:
    explicit ASTPrintVisitor(const std::string& rootFile)
        : out_(), rootFile_(rootFile), depth_(0) {}

    std::string str() const { return out_.str(); }

    void visit(ProgramNode& node) override {
        out_ << indent() << "Program" << formatForwardMetadata(node) << "\n";
        ++depth_;
        for (size_t i = 0; i < node.directives.size(); ++i) {
            node.directives[i]->accept(*this);
        }
        for (size_t i = 0; i < node.declarations.size(); ++i) {
            node.declarations[i]->accept(*this);
        }
        --depth_;
    }

    void visit(PreprocessorDirectiveNode& node) override {
        out_ << indent() << "PreprocessorDirective kind=" << node.directiveKind
             << " target=" << node.target;
        if (!node.replacement.empty()) {
            out_ << " value=" << node.replacement;
        }
        out_ << formatLocation(node) << "\n";
    }

    void visit(StructDeclNode& node) override {
        out_ << indent() << "StructDecl name=" << node.name
             << formatForwardMetadata(node) << formatLocation(node) << "\n";
        ++depth_;
        for (size_t i = 0; i < node.members.size(); ++i) {
            node.members[i]->accept(*this);
        }
        --depth_;
    }

    void visit(ParamNode& node) override {
        out_ << indent() << "Param name=" << node.name << " type=" << node.typeName;
        if (node.isConst) {
            out_ << " const=true";
        }
        if (!node.arrayDims.empty()) {
            out_ << " dims=" << formatDimsList(node.arrayDims);
        }
        out_ << formatForwardMetadata(node) << "\n";
    }

    void visit(FunctionDeclNode& node) override {
        out_ << indent() << "FuncDecl name=" << node.name
             << " returns=" << node.returnType;
        if (node.isPrototype) {
            out_ << " prototype=true";
        }
        out_ << formatForwardMetadata(node) << formatLocation(node) << "\n";
        ++depth_;
        for (size_t i = 0; i < node.params.size(); ++i) {
            node.params[i]->accept(*this);
        }
        if (node.body != nullptr) {
            node.body->accept(*this);
        }
        --depth_;
    }

    void visit(BlockNode& node) override {
        out_ << indent() << "Block" << formatForwardMetadata(node) << "\n";
        ++depth_;
        for (size_t i = 0; i < node.statements.size(); ++i) {
            node.statements[i]->accept(*this);
        }
        --depth_;
    }

    void visit(VarDeclNode& node) override {
        out_ << indent() << "VarDecl name=" << node.name << " type=" << node.typeName;
        if (node.isConst) {
            out_ << " const=true";
        }
        if (node.isStatic) {
            out_ << " static=true";
        }
        if (node.isAuto) {
            out_ << " auto=true";
        }
        out_ << formatForwardMetadata(node) << formatLocation(node) << "\n";
        if (node.initializer != nullptr) {
            ++depth_;
            node.initializer->accept(*this);
            --depth_;
        }
    }

    void visit(ArrayDeclNode& node) override {
        out_ << indent() << "ArrayDecl name=" << node.name
             << " type=" << node.typeName
             << " dims=" << formatDimsList(node.dims);
        if (node.isStatic) {
            out_ << " static=true";
        }
        out_ << formatForwardMetadata(node) << formatLocation(node) << "\n";
    }

    void visit(AssignStmtNode& node) override {
        if (node.op == "++" || node.op == "--") {
            out_ << indent() << "IncDec op=\"" << node.op << "\""
                 << (node.isPrefix ? " prefix=true" : " postfix=true")
                 << formatForwardMetadata(node) << formatLocation(node) << "\n";
            ++depth_;
            if (node.target != nullptr) {
                node.target->accept(*this);
            }
            --depth_;
            return;
        }
        out_ << indent() << "Assign op=\"" << node.op << "\""
             << formatForwardMetadata(node) << formatLocation(node) << "\n";
        ++depth_;
        if (node.target != nullptr) {
            node.target->accept(*this);
        }
        if (node.value != nullptr) {
            node.value->accept(*this);
        }
        --depth_;
    }

    void visit(IfStmtNode& node) override {
        out_ << indent() << "If" << formatForwardMetadata(node) << formatLocation(node) << "\n";
        ++depth_;
        if (node.condition != nullptr) {
            node.condition->accept(*this);
        }
        if (node.thenBlock != nullptr) {
            node.thenBlock->accept(*this);
        }
        for (size_t i = 0; i < node.elseIfBranches.size(); ++i) {
            out_ << indent() << "ElseIf @" << node.elseIfBranches[i]->line << "\n";
            ++depth_;
            node.elseIfBranches[i]->condition->accept(*this);
            node.elseIfBranches[i]->block->accept(*this);
            --depth_;
        }
        if (node.elseBlock != nullptr) {
            out_ << indent() << "Else\n";
            ++depth_;
            node.elseBlock->accept(*this);
            --depth_;
        }
        --depth_;
    }

    void visit(WhileStmtNode& node) override {
        out_ << indent() << "While" << formatForwardMetadata(node) << formatLocation(node) << "\n";
        ++depth_;
        if (node.condition != nullptr) {
            node.condition->accept(*this);
        }
        if (node.body != nullptr) {
            node.body->accept(*this);
        }
        --depth_;
    }

    void visit(ForStmtNode& node) override {
        out_ << indent() << "For" << formatForwardMetadata(node) << formatLocation(node) << "\n";
        ++depth_;
        if (node.initStmt != nullptr) {
            node.initStmt->accept(*this);
        }
        if (node.condition != nullptr) {
            node.condition->accept(*this);
        }
        if (node.updateStmt != nullptr) {
            node.updateStmt->accept(*this);
        }
        if (node.body != nullptr) {
            node.body->accept(*this);
        }
        --depth_;
    }

    void visit(CaseNode& node) override {
        out_ << indent() << "Case label=" << node.labelText
             << formatForwardMetadata(node) << formatLocation(node) << "\n";
        ++depth_;
        if (node.body != nullptr) {
            node.body->accept(*this);
        }
        --depth_;
    }

    void visit(SwitchStmtNode& node) override {
        out_ << indent() << "Switch" << formatForwardMetadata(node) << formatLocation(node) << "\n";
        ++depth_;
        if (node.condition != nullptr) {
            node.condition->accept(*this);
        }
        for (size_t i = 0; i < node.cases.size(); ++i) {
            node.cases[i]->accept(*this);
        }
        if (node.defaultBlock != nullptr) {
            out_ << indent() << "Default\n";
            ++depth_;
            node.defaultBlock->accept(*this);
            --depth_;
        }
        --depth_;
    }

    void visit(ReturnStmtNode& node) override {
        out_ << indent() << "Return" << formatForwardMetadata(node) << formatLocation(node) << "\n";
        if (node.value != nullptr) {
            ++depth_;
            node.value->accept(*this);
            --depth_;
        }
    }

    void visit(BreakStmtNode& node) override {
        out_ << indent() << "Break" << formatForwardMetadata(node) << formatLocation(node) << "\n";
    }

    void visit(ContinueStmtNode& node) override {
        out_ << indent() << "Continue" << formatForwardMetadata(node) << formatLocation(node) << "\n";
    }

    void visit(IOStmtNode& node) override {
        if (node.isPrint) {
            out_ << indent() << "Print args=" << node.printArgs.size()
                 << formatForwardMetadata(node) << formatLocation(node) << "\n";
            ++depth_;
            for (size_t i = 0; i < node.printArgs.size(); ++i) {
                node.printArgs[i]->accept(*this);
            }
            --depth_;
        } else {
            out_ << indent() << "Input" << formatForwardMetadata(node) << formatLocation(node) << "\n";
            if (node.inputTarget != nullptr) {
                ++depth_;
                node.inputTarget->accept(*this);
                --depth_;
            }
        }
    }

    void visit(FuncCallNode& node) override {
        out_ << indent() << "Call name=" << node.calleeName
             << " args=" << node.args.size()
             << formatForwardMetadata(node);
        if (node.isStatement) {
            out_ << formatLocation(node);
        }
        out_ << "\n";
        ++depth_;
        for (size_t i = 0; i < node.args.size(); ++i) {
            node.args[i]->accept(*this);
        }
        --depth_;
    }

    void visit(LValueNode& node) override {
        // Format LValue matching Spec Section 4.3 (ArrayAccess / MemberAccess / Identifier)
        if (node.isArrayAccess() && !node.isMemberAccess()) {
            out_ << indent() << "ArrayAccess name=" << node.baseName
                 << " indices=" << node.indices.size()
                 << formatForwardMetadata(node) << "\n";
            ++depth_;
            for (size_t i = 0; i < node.indices.size(); ++i) {
                node.indices[i]->accept(*this);
            }
            --depth_;
        } else if (node.isMemberAccess() && !node.isArrayAccess()) {
            std::string fullChain = node.baseName;
            for (size_t i = 0; i < node.memberChain.size(); ++i) {
                fullChain += "." + node.memberChain[i];
            }
            out_ << indent() << "MemberAccess target=" << fullChain
                 << formatForwardMetadata(node) << "\n";
        } else if (node.isArrayAccess() && node.isMemberAccess()) {
            std::string members;
            for (size_t i = 0; i < node.memberChain.size(); ++i) {
                members += "." + node.memberChain[i];
            }
            out_ << indent() << "LValue name=" << node.baseName
                 << " indices=" << node.indices.size()
                 << " members=" << members
                 << formatForwardMetadata(node) << "\n";
            ++depth_;
            for (size_t i = 0; i < node.indices.size(); ++i) {
                node.indices[i]->accept(*this);
            }
            --depth_;
        } else {
            out_ << indent() << "Identifier name=" << node.baseName
                 << formatForwardMetadata(node) << "\n";
        }
    }

    void visit(BinaryExprNode& node) override {
        out_ << indent() << "BinaryOp op=\"" << node.op << "\""
             << formatForwardMetadata(node) << "\n";
        ++depth_;
        if (node.left != nullptr)  node.left->accept(*this);
        if (node.right != nullptr) node.right->accept(*this);
        --depth_;
    }

    void visit(UnaryExprNode& node) override {
        out_ << indent() << "UnaryOp op=\"" << node.op << "\""
             << formatForwardMetadata(node) << "\n";
        ++depth_;
        if (node.operand != nullptr) node.operand->accept(*this);
        --depth_;
    }

    void visit(LiteralNode& node) override {
        const char* kindStr = "IntLiteral";
        switch (node.kind) {
            case LiteralKind::Int:    kindStr = "IntLiteral";    break;
            case LiteralKind::Float:  kindStr = "FloatLiteral";  break;
            case LiteralKind::Char:   kindStr = "CharLiteral";   break;
            case LiteralKind::String: kindStr = "StringLiteral"; break;
            case LiteralKind::Bool:   kindStr = "BoolLiteral";   break;
        }
        out_ << indent() << kindStr << " value=" << node.valueText
             << formatForwardMetadata(node) << "\n";
    }

    void visit(IdentifierExprNode& node) override {
        out_ << indent() << "Identifier name=" << node.name
             << formatForwardMetadata(node) << "\n";
    }

    void visit(ArrayAccessExprNode& node) override {
        out_ << indent() << "ArrayAccess name=" << node.arrayName
             << " indices=" << node.indices.size()
             << formatForwardMetadata(node) << "\n";
        ++depth_;
        for (size_t i = 0; i < node.indices.size(); ++i) {
            node.indices[i]->accept(*this);
        }
        --depth_;
    }

    void visit(MemberAccessExprNode& node) override {
        out_ << indent() << "MemberAccess member=" << node.memberName
             << formatForwardMetadata(node) << "\n";
        ++depth_;
        if (node.object != nullptr) {
            node.object->accept(*this);
        }
        --depth_;
    }
};

} // namespace

std::string ProgramNode::format(const std::string& rootFileName) const {
    ASTPrintVisitor printer(rootFileName);
    const_cast<ProgramNode*>(this)->accept(printer);
    return printer.str();
}

bool ProgramNode::writeToFile(const ProgramNode* root,
                              const std::string& rootFileName,
                              const std::string& outputPath,
                              ErrorList& errors) {
    std::ofstream out(outputPath);
    if (!out.is_open()) {
        errors.reportError(ErrorPhase::Parser, outputPath, 1, 1,
                           "unable to write AST file '" + outputPath + "'");
        return false;
    }
    if (root != nullptr) {
        out << root->format(rootFileName);
    }
    return true;
}

} // namespace citu

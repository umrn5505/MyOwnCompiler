#include "../../include/parser/parse_tree.hpp"
#include <fstream>
#include <iomanip>
#include <sstream>

namespace citu {

namespace {

bool shouldShowLineAnnotation(const std::string& symbol) {
    return symbol == "FunctionDecl" ||
           symbol == "StructDecl" ||
           symbol == "GlobalVarDecl" ||
           symbol == "Statement";
}

void formatNodeRecursive(const ParseTreeNode* node,
                         int depth,
                         const std::string& rootFile,
                         std::ostringstream& out) {
    if (node == nullptr) return;

    std::string indent(static_cast<size_t>(depth * 2), ' ');

    if (node->isTerminal) {
        out << indent << node->symbol << " \"" << node->token.lexeme << "\"\n";
        return;
    }

    std::string header = indent + node->symbol;
    if (!node->note.empty()) {
        if (header.size() < 40) {
            header.append(40 - header.size(), ' ');
        } else {
            header.append("  ");
        }
        header += node->note;
    } else if (shouldShowLineAnnotation(node->symbol) && node->line > 0) {
        if (header.size() < 40) {
            header.append(40 - header.size(), ' ');
        } else {
            header.append("  ");
        }
        if (!node->file.empty() && !rootFile.empty() && node->file != rootFile) {
            header += "[" + node->file + " line " + std::to_string(node->line) + "]";
        } else {
            header += "[line " + std::to_string(node->line) + "]";
        }
    }

    out << header << "\n";

    for (size_t i = 0; i < node->children.size(); ++i) {
        formatNodeRecursive(node->children[i], depth + 1, rootFile, out);
    }
}

} // namespace

std::string ParseTreeNode::format(const std::string& rootFileName) const {
    std::ostringstream out;
    formatNodeRecursive(this, 0, rootFileName, out);
    return out.str();
}

bool ParseTreeNode::writeToFile(const ParseTreeNode* root,
                                const std::string& rootFileName,
                                const std::string& outputPath,
                                ErrorList& errors) {
    std::ofstream out(outputPath);
    if (!out.is_open()) {
        errors.reportError(ErrorPhase::Parser, outputPath, 1, 1,
                           "unable to write parse tree file '" + outputPath + "'");
        return false;
    }
    if (root != nullptr) {
        out << root->format(rootFileName);
    }
    return true;
}

} // namespace citu

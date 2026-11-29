#ifndef CITU_TAC_HPP
#define CITU_TAC_HPP

#include <string>

namespace citu {

// ============================================================================
// Quadruple — Single Three-Address Code (TAC) Instruction
// Represents (op, arg1, arg2, result) with at most one operator & 3 addresses.
// ============================================================================
struct Quadruple {
    std::string op;     // "+", "-", "*", "/", "%", "neg", "not", "=", "<", "==", "GOTO", "IF_FALSE_GOTO", "PARAM", "CALL", "RETURN", "[]=", "=[]"
    std::string arg1;   // first operand (variable, temp "t0", or literal "50")
    std::string arg2;   // second operand (empty for unary, copy, jump, etc.)
    std::string result; // destination variable/temp, target block label, or array name

    Quadruple() : op(""), arg1(""), arg2(""), result("") {}

    Quadruple(const std::string& operation,
              const std::string& a1,
              const std::string& a2,
              const std::string& res)
        : op(operation), arg1(a1), arg2(a2), result(res) {}

    // Formats this quadruple as human-readable Three-Address Code
    std::string toTACString() const {
        if (op == "=") {
            return result + " = " + arg1;
        }
        if (op == "neg") {
            return result + " = - " + arg1;
        }
        if (op == "not") {
            return result + " = not " + arg1;
        }
        if (op == "GOTO") {
            return "GOTO " + result;
        }
        if (op == "IF_FALSE_GOTO") {
            return "IF_FALSE " + arg1 + " GOTO " + result;
        }
        if (op == "IF_TRUE_GOTO") {
            return "IF_TRUE " + arg1 + " GOTO " + result;
        }
        if (op == "PARAM") {
            return "PARAM " + arg1;
        }
        if (op == "CALL") {
            if (result.empty()) {
                return "CALL " + arg1 + ", " + arg2;
            }
            return result + " = CALL " + arg1 + ", " + arg2;
        }
        if (op == "RETURN") {
            if (arg1.empty()) {
                return "RETURN";
            }
            return "RETURN " + arg1;
        }
        if (op == "[]=") {
            // result[arg1] = arg2  (arg1 is byte offset, arg2 is value)
            return result + "[" + arg1 + "] = " + arg2;
        }
        if (op == "=[]") {
            // result = arg1[arg2]  (arg1 is base/array, arg2 is byte offset)
            return result + " = " + arg1 + "[" + arg2 + "]";
        }
        // Standard binary operator: result = arg1 op arg2
        return result + " = " + arg1 + " " + op + " " + arg2;
    }
};

} // namespace citu

#endif // CITU_TAC_HPP

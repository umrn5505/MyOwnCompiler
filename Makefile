CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -Wpedantic -Iinclude
SANFLAGS := -fsanitize=address,undefined -fno-omit-frame-pointer -g

LEXER_SRCS    := src/lexer/preprocessor.cpp src/lexer/lexer.cpp
PARSER_SRCS   := src/parser/parse_tree.cpp src/parser/ast.cpp src/parser/parser.cpp
SEMANTIC_SRCS := src/semantic/symbol_table.cpp src/semantic/semantic_analyzer.cpp
IR_SRCS       := src/ir/ir_generator.cpp
OPT_SRCS      := src/optimizer/local_optimizer.cpp src/optimizer/data_flow.cpp src/optimizer/global_optimizer.cpp src/optimizer/ir_optimizer.cpp
CODEGEN_SRCS  := src/codegen/register_allocator.cpp src/codegen/arm64_emitter.cpp
CLI_LIB_SRCS  := src/cli/cli_parser.cpp src/cli/binary_itemizer.cpp
LINKER_SRCS   := src/linker/object_builder.cpp src/linker/linker.cpp
AI_OPT_SRCS   := src/ai_opt/ai_optimizer.cpp
LIB_SRCS      := $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(IR_SRCS) $(OPT_SRCS) $(CODEGEN_SRCS) $(CLI_LIB_SRCS) $(LINKER_SRCS) $(AI_OPT_SRCS)
CLI_SRC       := src/main.cpp

TEST_P2_SRC := tests/test_phase2_qa_qc.cpp
TEST_P3_SRC := tests/test_phase3_qa_qc.cpp
TEST_P4_SRC := tests/test_phase4_qa_qc.cpp
TEST_P5_SRC := tests/test_phase5_qa_qc.cpp
TEST_P6_SRC := tests/test_phase6_qa_qc.cpp
TEST_P7_SRC := tests/test_phase7_qa_qc.cpp
TEST_P8_SRC := tests/test_phase8_qa_qc.cpp

HEADERS := include/common/error_reporter.hpp \
           include/common/token.hpp \
           include/common/node_list.hpp \
           include/lexer/preprocessor.hpp \
           include/lexer/lexer.hpp \
           include/parser/parse_tree.hpp \
           include/parser/ast.hpp \
           include/parser/parser.hpp \
           include/semantic/symbol_table.hpp \
           include/semantic/semantic_analyzer.hpp \
           include/ir/tac.hpp \
           include/ir/basic_block.hpp \
           include/ir/cfg.hpp \
           include/ir/ir_generator.hpp \
           include/optimizer/local_optimizer.hpp \
           include/optimizer/data_flow.hpp \
           include/optimizer/global_optimizer.hpp \
           include/optimizer/ir_optimizer.hpp \
           include/codegen/register_allocator.hpp \
           include/codegen/arm64_emitter.hpp \
           include/cli/cli_parser.hpp \
           include/cli/binary_itemizer.hpp \
           include/linker/object_builder.hpp \
           include/linker/linker.hpp \
           include/ai_opt/ai_optimizer.hpp

BIN_CLI        := cituc
BIN_CLI_COMPAT := citu
BIN_TEST_P2 := test_phase2_qa_qc
BIN_TEST_P3 := test_phase3_qa_qc
BIN_TEST_P4 := test_phase4_qa_qc
BIN_TEST_P5 := test_phase5_qa_qc
BIN_TEST_P6 := test_phase6_qa_qc
BIN_TEST_P7 := test_phase7_qa_qc
BIN_TEST_P8 := test_phase8_qa_qc
BIN_QA_P2   := test_phase2_qa_qc_asan
BIN_QA_P3   := test_phase3_qa_qc_asan
BIN_QA_P4   := test_phase4_qa_qc_asan
BIN_QA_P5   := test_phase5_qa_qc_asan
BIN_QA_P6   := test_phase6_qa_qc_asan
BIN_QA_P7   := test_phase7_qa_qc_asan
BIN_QA_P8   := test_phase8_qa_qc_asan

.PHONY: all build test qa examples clean

all: build

build: $(BIN_CLI) $(BIN_CLI_COMPAT)

$(BIN_CLI): $(LIB_SRCS) $(CLI_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(LIB_SRCS) $(CLI_SRC) -o $(BIN_CLI)

$(BIN_CLI_COMPAT): $(BIN_CLI)
	cp $(BIN_CLI) $(BIN_CLI_COMPAT)

$(BIN_TEST_P2): $(LEXER_SRCS) $(TEST_P2_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(LEXER_SRCS) $(TEST_P2_SRC) -o $(BIN_TEST_P2)

$(BIN_TEST_P3): $(LEXER_SRCS) $(PARSER_SRCS) $(TEST_P3_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(LEXER_SRCS) $(PARSER_SRCS) $(TEST_P3_SRC) -o $(BIN_TEST_P3)

$(BIN_TEST_P4): $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(TEST_P4_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(TEST_P4_SRC) -o $(BIN_TEST_P4)

$(BIN_TEST_P5): $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(IR_SRCS) $(TEST_P5_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(IR_SRCS) $(TEST_P5_SRC) -o $(BIN_TEST_P5)

$(BIN_TEST_P6): $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(IR_SRCS) $(OPT_SRCS) $(TEST_P6_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(IR_SRCS) $(OPT_SRCS) $(TEST_P6_SRC) -o $(BIN_TEST_P6)

$(BIN_TEST_P7): $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(IR_SRCS) $(OPT_SRCS) $(CODEGEN_SRCS) $(TEST_P7_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(IR_SRCS) $(OPT_SRCS) $(CODEGEN_SRCS) $(TEST_P7_SRC) -o $(BIN_TEST_P7)

$(BIN_TEST_P8): $(LIB_SRCS) $(TEST_P8_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(LIB_SRCS) $(TEST_P8_SRC) -o $(BIN_TEST_P8)

test: $(BIN_TEST_P2) $(BIN_TEST_P3) $(BIN_TEST_P4) $(BIN_TEST_P5) $(BIN_TEST_P6) $(BIN_TEST_P7) $(BIN_TEST_P8)
	./$(BIN_TEST_P2)
	./$(BIN_TEST_P3)
	./$(BIN_TEST_P4)
	./$(BIN_TEST_P5)
	./$(BIN_TEST_P6)
	./$(BIN_TEST_P7)
	./$(BIN_TEST_P8)

qa: $(LIB_SRCS) $(TEST_P2_SRC) $(TEST_P3_SRC) $(TEST_P4_SRC) $(TEST_P5_SRC) $(TEST_P6_SRC) $(TEST_P7_SRC) $(TEST_P8_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) $(LEXER_SRCS) $(TEST_P2_SRC) -o $(BIN_QA_P2)
	./$(BIN_QA_P2)
	rm -f $(BIN_QA_P2)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) $(LEXER_SRCS) $(PARSER_SRCS) $(TEST_P3_SRC) -o $(BIN_QA_P3)
	./$(BIN_QA_P3)
	rm -f $(BIN_QA_P3)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(TEST_P4_SRC) -o $(BIN_QA_P4)
	./$(BIN_QA_P4)
	rm -f $(BIN_QA_P4)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(IR_SRCS) $(TEST_P5_SRC) -o $(BIN_QA_P5)
	./$(BIN_QA_P5)
	rm -f $(BIN_QA_P5)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(IR_SRCS) $(OPT_SRCS) $(TEST_P6_SRC) -o $(BIN_QA_P6)
	./$(BIN_QA_P6)
	rm -f $(BIN_QA_P6)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) $(LEXER_SRCS) $(PARSER_SRCS) $(SEMANTIC_SRCS) $(IR_SRCS) $(OPT_SRCS) $(CODEGEN_SRCS) $(TEST_P7_SRC) -o $(BIN_QA_P7)
	./$(BIN_QA_P7)
	rm -f $(BIN_QA_P7)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) $(LIB_SRCS) $(TEST_P8_SRC) -o $(BIN_QA_P8)
	./$(BIN_QA_P8)
	rm -f $(BIN_QA_P8)

examples: $(BIN_CLI)
	./$(BIN_CLI) examples/01_grade_calculator.citu --emit-all
	./$(BIN_CLI) examples/02_matrix_sensor_stats.citu --emit-all
	./$(BIN_CLI) examples/03_inventory_struct.citu --emit-all

clean:
	rm -rf $(BIN_CLI) $(BIN_CLI_COMPAT) $(BIN_TEST_P2) $(BIN_TEST_P3) $(BIN_TEST_P4) $(BIN_TEST_P5) $(BIN_TEST_P6) $(BIN_TEST_P7) $(BIN_TEST_P8) \
	       $(BIN_QA_P2) $(BIN_QA_P3) $(BIN_QA_P4) $(BIN_QA_P5) $(BIN_QA_P6) $(BIN_QA_P7) $(BIN_QA_P8) *.dSYM \
	       examples/*.prep examples/*.tokens examples/*.parsetree examples/*.ast examples/*.symtab examples/*.ir examples/*.opt.ir examples/*.s examples/*.o examples/*.out examples/*.linkmap examples/*.layout.txt examples/*.ai.*

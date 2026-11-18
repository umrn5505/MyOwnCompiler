CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -Wpedantic -Iinclude
SANFLAGS := -fsanitize=address,undefined -fno-omit-frame-pointer -g

LEXER_SRCS  := src/lexer/preprocessor.cpp src/lexer/lexer.cpp
PARSER_SRCS := src/parser/parse_tree.cpp src/parser/ast.cpp src/parser/parser.cpp
LIB_SRCS    := $(LEXER_SRCS) $(PARSER_SRCS)
CLI_SRC     := src/main.cpp

TEST_P2_SRC := tests/test_phase2_qa_qc.cpp
TEST_P3_SRC := tests/test_phase3_qa_qc.cpp

HEADERS := include/common/error_reporter.hpp \
           include/common/token.hpp \
           include/common/node_list.hpp \
           include/lexer/preprocessor.hpp \
           include/lexer/lexer.hpp \
           include/parser/parse_tree.hpp \
           include/parser/ast.hpp \
           include/parser/parser.hpp

BIN_CLI     := citu
BIN_TEST_P2 := test_phase2_qa_qc
BIN_TEST_P3 := test_phase3_qa_qc
BIN_QA_P2   := test_phase2_qa_qc_asan
BIN_QA_P3   := test_phase3_qa_qc_asan

.PHONY: all build test qa examples clean

all: build

build: $(BIN_CLI)

$(BIN_CLI): $(LIB_SRCS) $(CLI_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(LIB_SRCS) $(CLI_SRC) -o $(BIN_CLI)

$(BIN_TEST_P2): $(LEXER_SRCS) $(TEST_P2_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(LEXER_SRCS) $(TEST_P2_SRC) -o $(BIN_TEST_P2)

$(BIN_TEST_P3): $(LIB_SRCS) $(TEST_P3_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(LIB_SRCS) $(TEST_P3_SRC) -o $(BIN_TEST_P3)

test: $(BIN_TEST_P2) $(BIN_TEST_P3)
	./$(BIN_TEST_P2)
	./$(BIN_TEST_P3)

qa: $(LIB_SRCS) $(TEST_P2_SRC) $(TEST_P3_SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) $(LEXER_SRCS) $(TEST_P2_SRC) -o $(BIN_QA_P2)
	./$(BIN_QA_P2)
	rm -f $(BIN_QA_P2)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) $(LIB_SRCS) $(TEST_P3_SRC) -o $(BIN_QA_P3)
	./$(BIN_QA_P3)
	rm -f $(BIN_QA_P3)

examples: $(BIN_CLI)
	./$(BIN_CLI) examples/01_grade_calculator.citu --emit-all
	./$(BIN_CLI) examples/02_matrix_sensor_stats.citu --emit-all
	./$(BIN_CLI) examples/03_inventory_struct.citu --emit-all

clean:
	rm -rf $(BIN_CLI) $(BIN_TEST_P2) $(BIN_TEST_P3) $(BIN_QA_P2) $(BIN_QA_P3) *.dSYM \
	       examples/*.prep examples/*.tokens examples/*.parsetree examples/*.ast

CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -Wpedantic -Iinclude
SANFLAGS := -fsanitize=address,undefined -fno-omit-frame-pointer -g

LIB_SRCS := src/preprocessor.cpp src/lexer.cpp
CLI_SRC  := src/main.cpp
TEST_SRC := tests/test_phase2_qa_qc.cpp

BIN_CLI  := citu
BIN_TEST := test_phase2_qa_qc
BIN_QA   := test_phase2_qa_qc_asan

.PHONY: all build test qa examples clean

all: build

build: $(BIN_CLI)

$(BIN_CLI): $(LIB_SRCS) $(CLI_SRC) include/error_reporter.hpp include/token.hpp include/preprocessor.hpp include/lexer.hpp
	$(CXX) $(CXXFLAGS) $(LIB_SRCS) $(CLI_SRC) -o $(BIN_CLI)

$(BIN_TEST): $(LIB_SRCS) $(TEST_SRC) include/error_reporter.hpp include/token.hpp include/preprocessor.hpp include/lexer.hpp
	$(CXX) $(CXXFLAGS) $(LIB_SRCS) $(TEST_SRC) -o $(BIN_TEST)

test: $(BIN_TEST)
	./$(BIN_TEST)

qa: $(LIB_SRCS) $(TEST_SRC) include/error_reporter.hpp include/token.hpp include/preprocessor.hpp include/lexer.hpp
	$(CXX) $(CXXFLAGS) $(SANFLAGS) $(LIB_SRCS) $(TEST_SRC) -o $(BIN_QA)
	./$(BIN_QA)
	rm -f $(BIN_QA)

examples: $(BIN_CLI)
	./$(BIN_CLI) examples/01_grade_calculator.citu
	./$(BIN_CLI) examples/02_matrix_sensor_stats.citu
	./$(BIN_CLI) examples/03_inventory_struct.citu

clean:
	rm -rf $(BIN_CLI) $(BIN_TEST) $(BIN_QA) *.dSYM examples/*.prep examples/*.tokens

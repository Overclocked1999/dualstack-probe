CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined

test: test_logic
	./test_logic

test_logic: test_logic.cpp ../../src/probe_logic.h
	$(CXX) $(CXXFLAGS) -o $@ test_logic.cpp

clean:
	rm -f test_logic

.PHONY: test clean

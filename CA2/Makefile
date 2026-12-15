CXX := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -MMD -MP
TARGET := os_project2
SOURCES := $(wildcard src/*.cpp)
OBJECTS := $(patsubst src/%.cpp,build/%.o,$(SOURCES))

TEST_REPAIR := build/test_repair
EXPERIMENTS := build/fork_memory build/missing_eof build/large_pipe_wait

.PHONY: all test clean experiments

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(CXXFLAGS) $^ -o $@

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build:
	mkdir -p build

$(TEST_REPAIR): tests/test_repair.cpp include/algorithms.hpp | build
	$(CXX) $(CXXFLAGS) $< -o $@

build/fork_memory: experiments/fork_memory.cpp | build
	$(CXX) $(CXXFLAGS) $< -o $@

build/missing_eof: experiments/missing_eof.cpp | build
	$(CXX) $(CXXFLAGS) -pthread $< -o $@

build/large_pipe_wait: experiments/large_pipe_wait.cpp | build
	$(CXX) $(CXXFLAGS) $< -o $@

experiments: $(EXPERIMENTS)

test: all $(TEST_REPAIR) $(EXPERIMENTS)
	./$(TEST_REPAIR)
	python3 tests/run_tests.py ./$(TARGET)
	python3 tests/run_experiments.py $(EXPERIMENTS)

clean:
	rm -rf build $(TARGET) output.txt .output.txt.tmp.*

-include $(OBJECTS:.o=.d)

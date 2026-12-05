# Makefile - Process and System Monitor (mini htop)
#   make          build bin/procmon and bin/zombie_demo
#   make test     build and run the unit tests
#   make clean    remove build output
CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -Iinclude -MMD -MP

LIB_SRC := src/proc_reader.cpp src/cpu_tracker.cpp src/process_view.cpp src/process_tree.cpp \
           src/logger.cpp src/events.cpp src/control.cpp src/terminal.cpp src/ui.cpp
LIB_OBJ := $(LIB_SRC:src/%.cpp=build/%.o)

all: bin/procmon bin/zombie_demo

bin/procmon: $(LIB_OBJ) build/main.o | bin
	$(CXX) $(CXXFLAGS) -o $@ $^

bin/zombie_demo: build/zombie_demo.o | bin
	$(CXX) $(CXXFLAGS) -o $@ $^

bin/test_units: $(LIB_OBJ) build/test_units.o | bin
	$(CXX) $(CXXFLAGS) -o $@ $^

build/%.o: src/%.cpp | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

build/test_units.o: tests/test_units.cpp | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

bin build logs:
	mkdir -p $@

test: bin/test_units
	./bin/test_units

clean:
	rm -rf build bin

.PHONY: all test clean
-include $(wildcard build/*.d)

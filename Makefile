CXX ?= c++
CPPFLAGS += -Iinclude
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
SOURCES := $(wildcard src/*.cpp tests/*.cpp benchmarks/*.cpp)
HEADERS := $(wildcard include/minidb/*.hpp)

.PHONY: all test benchmark clean
all: minidb

minidb: $(SOURCES) $(HEADERS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(SOURCES) -o $@

test: minidb
	./minidb --test

benchmark: minidb
	./minidb --benchmark

clean:
	rm -f minidb

.PHONY: studio studio-test
studio: minidb
	python3 studio/server.py

studio-test: minidb
	python3 tests/test_studio.py

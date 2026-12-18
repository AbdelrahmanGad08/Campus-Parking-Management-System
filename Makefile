CXX      ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -O2 -Iinclude -MMD -MP
LDLIBS   ?= -lsqlite3 -pthread
SRC      := $(wildcard src/*.cpp)
OBJ      := $(SRC:src/%.cpp=build/%.o)

campus_parking: $(OBJ) build/main.o
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDLIBS)

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/main.o: main.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

campus_server: $(OBJ) build/server.o
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDLIBS)

build/server.o: server.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

campus_cli: $(OBJ) build/cli.o
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDLIBS)

build/cli.o: cli.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build:
	mkdir -p build

run: campus_parking
	./campus_parking

TESTS := point1_regression security_tests security_qr_audit_tests point2_account_tests point2_space_tests point3_storage_tests point5_acceptance_tests point7_web_tests

check: $(TESTS:%=build/%)
	@for t in $(TESTS); do ./build/$$t || exit 1; done

build/%: build/%.o $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDLIBS)

build/%.o: tests/automated/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

-include $(wildcard build/*.d)

clean:
	rm -rf build campus_parking campus_cli campus_server

.PHONY: run check clean cli server

server: campus_server

cli: campus_cli

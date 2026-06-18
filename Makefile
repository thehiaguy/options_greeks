# GNU make build (Linux / macOS / MSYS2 or Git Bash on Windows).
# Windows users without make can use ./build.ps1 or CMake instead.

CXX      ?= g++
CXXSTD   ?= c++20
CXXFLAGS ?= -std=$(CXXSTD) -O2 -Wall -Wextra -Iinclude
# Static-link the C++ runtime so the binary is self-contained (MinGW).
LDFLAGS  ?= -static

BIN := bin
CORE_SRC    := $(wildcard src/*.cpp)
CORE_NOMAIN := $(filter-out src/main.cpp,$(CORE_SRC))
TEST_SRC    := $(wildcard tests/*.cpp)

APP   := $(BIN)/option_greeks
TESTS := $(BIN)/og_tests

.PHONY: all app tests check run clean
all: app tests

app: $(APP)
tests: $(TESTS)

$(APP): $(CORE_SRC) | $(BIN)
	$(CXX) $(CXXFLAGS) $(CORE_SRC) -o $@ $(LDFLAGS)

$(TESTS): $(CORE_NOMAIN) $(TEST_SRC) | $(BIN)
	$(CXX) $(CXXFLAGS) -Itests $(CORE_NOMAIN) $(TEST_SRC) -o $@ $(LDFLAGS)

$(BIN):
	mkdir -p $(BIN)

check: tests
	./$(TESTS)

run: app
	./$(APP)

clean:
	rm -rf $(BIN)

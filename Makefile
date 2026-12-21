CXX      ?= g++
CC       ?= gcc
CXXFLAGS ?= -std=c++20 -O3 -Wall -Wextra -Wpedantic -Iinclude -Isrc
CFLAGS   ?= -std=c11 -O3 -Wall -Wextra -Wpedantic -Iinclude
LIB_VER  := 1.0.0
LIB_SO   := build/libcipherngp.so
LIB_SOV  := build/libcipherngp.so.1
LIB_REAL := build/libcipherngp.so.$(LIB_VER)

CORE_SRCS := \
	src/core/cartridge.cpp \
	src/core/bus.cpp \
	src/core/tlcs900h.cpp \
	src/core/z80.cpp \
	src/core/k2ge.cpp \
	src/core/apu.cpp \
	src/core/timers.cpp \
	src/core/interrupts.cpp \
	src/core/bios_hle.cpp \
	src/core/input.cpp \
	src/core/rtc.cpp \
	src/core/savestate.cpp \
	src/core/system.cpp \
	src/core/Api.cpp

CORE_PIC_OBJS := $(patsubst src/%.cpp,build/pic/%.o,$(CORE_SRCS))
CORE_STA_OBJS := $(patsubst src/%.cpp,build/sta/%.o,$(CORE_SRCS))

.PHONY: all lib static cli gui test clean

all: lib static cli gui test

build/pic/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -fPIC -fvisibility=hidden -fvisibility-inlines-hidden -c $< -o $@

build/sta/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Standalone Linux shared library (.so)
lib: $(LIB_REAL)

$(LIB_REAL): $(CORE_PIC_OBJS)
	@mkdir -p build
	$(CXX) -shared -Wl,-soname,libcipherngp.so.1 $^ -o $@
	ln -sf libcipherngp.so.$(LIB_VER) $(LIB_SOV)
	ln -sf libcipherngp.so.1 $(LIB_SO)

# Optional static archive
static: build/libcipherngp.a

build/libcipherngp.a: $(CORE_STA_OBJS)
	@mkdir -p build
	ar rcs $@ $^

# Headless CLI
cli: static
	@mkdir -p build/frontend
	$(CXX) $(CXXFLAGS) -c src/frontend/main_cli.cpp -o build/frontend/main_cli.o
	$(CXX) $(CXXFLAGS) build/frontend/main_cli.o build/libcipherngp.a -o build/cipherngp_cli

# CipherSMS-style desktop GUI (uses runtime dlopen for libSDL2-2.0.so.0 + libcairo.so.2 + libz)
gui: lib
	@mkdir -p build/frontend
	$(CXX) $(CXXFLAGS) src/frontend/gui_ciphersms.cpp -Lbuild -lcipherngp -lz -ldl -Wl,-rpath,'$$ORIGIN' -o build/cipherngp

# Unit, integration, and pure-C shared-library ABI tests
test: lib static
	$(CXX) $(CXXFLAGS) tests/test_cipherngp.cpp build/libcipherngp.a -o build/cipherngp_tests
	./build/cipherngp_tests
	$(CC) $(CFLAGS) tests/abi_pure_c.c -Lbuild -lcipherngp -Wl,-rpath,'$$ORIGIN' -o build/cipherngp_abi_c
	./build/cipherngp_abi_c

clean:
	rm -rf build

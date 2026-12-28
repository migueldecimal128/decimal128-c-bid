# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20)
project(decimal128_c_bid C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Generate compile_commands.json for editor IntelliSense (VSCode C/C++ / clangd).
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

enable_testing()

# Dwords are bit-buckets and all dword arithmetic is intended to wrap (two's
# complement), matching Swift's &*/&-/&<< and the JVM's wrapping `long` ops.
# -fwrapv makes signed +/-/* overflow defined-wrapping so the core can spell
# that arithmetic with plain signed operators instead of cast-through-unsigned
# helpers. Applied project-wide (all targets, incl. the static-inline headers
# every TU instantiates) for uniformity. Note: GCC scopes -fwrapv to +/-/*;
# logical bit-assembly shifts whose result can exceed the signed range stay
# spelled as unsigned shifts, which are defined everywhere regardless.
# MSVC has no -fwrapv (and rejects the flag); it compiles signed overflow as
# two's-complement wrap in practice, so the same arithmetic holds there.
if(NOT MSVC)
    add_compile_options(-fwrapv)
endif()

# Warning flags differ by toolchain; -Wall/-Wextra are GCC/Clang spellings.
if(MSVC)
    set(DECIMAL128C_WARN_FLAGS "")
else()
    set(DECIMAL128C_WARN_FLAGS -Wall -Wextra)
endif()

# Link-Time Optimization in Release builds. The core's hot arithmetic chain
# (add -> divPow10 -> finalize) spans translation units by design -- the
# cross-platform code-size regime keeps these as separate, non-inline units.
# Full LTO recovers that cross-TU inlining at link, closing the far-exponent
# add/subtract gap to Intel libbid (arm64 FE add/sub: ~1.97x behind -> ~parity)
# with no change to the source shape. Explicit `-flto` (full, not CMake's
# thin-LTO IPO default on AppleClang) on both compile and link, because the
# cross-TU inlining is realized at the FINAL LINK. Release-only: LTO trades
# build time and code size, exactly what the regime otherwise avoids.
#
# NOTE for downstream consumers: a static library is just an archive of objects,
# so the cross-TU inlining happens when the final binary is linked. A consumer
# that links the prebuilt archive with a plain (non-LTO) link gets only part of
# the win; build consumers Release/`-flto` (or link the core via `-flto`) for the
# full effect. Disable with -DDECIMAL128C_NO_LTO=ON.
option(DECIMAL128C_NO_LTO "Disable Link-Time Optimization in Release builds" OFF)
# -flto is the GCC/Clang spelling; skip on MSVC (its LTO is /GL + /LTCG).
if(NOT DECIMAL128C_NO_LTO AND NOT MSVC)
    string(APPEND CMAKE_C_FLAGS_RELEASE " -flto")
    string(APPEND CMAKE_EXE_LINKER_FLAGS_RELEASE " -flto")
endif()
# Not CMAKE_CXX_FLAGS_RELEASE here: the root project declares only C, and setting
# that variable before enable_language(CXX) hides CMake's default "-O3 -DNDEBUG",
# so the C++ benchmark compiled at -O0. benchmark/CMakeLists.txt appends -flto
# after it enables C++.

add_subdirectory(primitive)
add_subdirectory(core)
add_subdirectory(rosetta)

# Benchmark vs Intel libbid. No-op unless configured with -DDECIMAL128C_BENCH=ON
# (the subdir early-returns otherwise), so normal builds are unaffected.
add_subdirectory(benchmark)

# Standalone telco benchmark
add_subdirectory(benchmark/telco)

# Transcendental microbenchmark (exp/ln/pow; D48CWorkOrder.md C-7)
add_subdirectory(benchmark/transc)


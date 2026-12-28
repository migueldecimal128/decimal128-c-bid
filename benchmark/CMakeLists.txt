# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# libbid vs decimal128-c benchmark. OFF by default; enable with
#   cmake -B build -DDECIMAL128C_BENCH=ON -DLIBBID_A=/path/to/libbid.a
# Built natively on the target arch (see README); never built in a normal build.

option(DECIMAL128C_BENCH "Build the libbid-vs-decimal128-c benchmark" OFF)
if(NOT DECIMAL128C_BENCH)
    return()
endif()

# The root project declares only C; the benchmark TU is C++.
enable_language(CXX)
# The C++ Release flags take -flto here, after enable_language(CXX) has given them
# CMake's default "-O3 -DNDEBUG" (appending before that left them at -O0).
if(NOT DECIMAL128C_NO_LTO AND NOT MSVC)
    string(APPEND CMAKE_CXX_FLAGS_RELEASE " -flto")
endif()

# --- libbid archive (built separately in the matching config) ----------------
# Build it with:  CALL_BY_REF=0 GLOBAL_RND=0 GLOBAL_FLAGS=0 CFLAGS_OPT="-O2 ..."
set(LIBBID_DIR "$ENV{HOME}/intel-libbid/IntelRDFPMathLib20U4/LIBRARY"
    CACHE PATH "Intel RDFP math library dir (contains libbid.a after build)")
find_library(LIBBID_A NAMES bid libbid PATHS "${LIBBID_DIR}" NO_DEFAULT_PATH)
if(NOT LIBBID_A)
    message(FATAL_ERROR
        "libbid.a not found in ${LIBBID_DIR}. Build it first (see benchmark/README.md) "
        "or pass -DLIBBID_A=/abs/path/to/libbid.a")
endif()

# --- decNumber / decQuad: the DPD fixed-128 peer -----------------------------
# Built from source (decQuad.c #includes decCommon.c + decBasic.c). Fetch with:
#   curl -sLO http://speleotrove.com/decimal/decNumber-icu-368.zip && unzip
# into ~/decnumber/ (default DECNUMBER_DIR), or pass -DDECNUMBER_DIR=/abs/path.
set(DECNUMBER_DIR "$ENV{HOME}/decnumber/decNumber"
    CACHE PATH "decNumber source dir (decContext.c, decQuad.c, ...)")
if(NOT EXISTS "${DECNUMBER_DIR}/decQuad.c")
    message(FATAL_ERROR
        "decNumber not found in ${DECNUMBER_DIR} (need decQuad.c). Fetch "
        "speleotrove.com/decimal/decNumber-icu-368.zip (see benchmark/README.md).")
endif()
add_library(decquad STATIC "${DECNUMBER_DIR}/decContext.c" "${DECNUMBER_DIR}/decQuad.c")
target_include_directories(decquad PUBLIC "${DECNUMBER_DIR}")
target_compile_definitions(decquad PUBLIC DECLITEND=1)  # little-endian (arm64/x86-64)
target_compile_options(decquad PRIVATE -O3 -march=native)

# --- mpdecimal / libmpdec: the arbitrary-precision peer ----------------------
# Stefan Krah's mpdecimal (the library behind CPython's `decimal`). Build it
# first at -O3 (see benchmark/README.md): ./configure CFLAGS="-O3" && make. Default
# MPDECIMAL_DIR points at the release tree's libmpdec/ (holds the header + .a).
set(MPDECIMAL_DIR "$ENV{HOME}/libmpdec/mpdecimal-4.0.1/libmpdec"
    CACHE PATH "mpdecimal libmpdec dir (contains mpdecimal.h and libmpdec.a)")
# Force the STATIC archive: the tree ships both libmpdec.a and libmpdec.dylib,
# and the dylib's install_name is /usr/local/lib (not installed) -> dyld fails at
# runtime. Static also keeps the benchmark self-contained + reproducible.
set(_mpd_saved_suffixes ${CMAKE_FIND_LIBRARY_SUFFIXES})
set(CMAKE_FIND_LIBRARY_SUFFIXES ".a")
find_library(MPDEC_A NAMES mpdec libmpdec PATHS "${MPDECIMAL_DIR}" NO_DEFAULT_PATH)
set(CMAKE_FIND_LIBRARY_SUFFIXES ${_mpd_saved_suffixes})
if(NOT MPDEC_A OR NOT EXISTS "${MPDECIMAL_DIR}/mpdecimal.h")
    message(FATAL_ERROR
        "mpdecimal not found in ${MPDECIMAL_DIR} (need mpdecimal.h + libmpdec.a). "
        "Build it (see benchmark/README.md) or pass -DMPDECIMAL_DIR=/abs/path.")
endif()

# --- Google Benchmark (prefer an installed package; else fetch) --------------
find_package(benchmark QUIET)
if(NOT benchmark_FOUND)
    include(FetchContent)
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(googlebenchmark
        GIT_REPOSITORY https://github.com/google/benchmark.git
        GIT_TAG v1.9.1)
    FetchContent_MakeAvailable(googlebenchmark)
endif()

# --- the benchmark executable ------------------------------------------------
add_executable(bench_libbid_vs_d128 bench_main.cpp bid_inputs.cpp)
target_compile_features(bench_libbid_vs_d128 PRIVATE cxx_std_20)
# Match decimal128-c's wrapping-arithmetic posture; opt flags come from the
# build type / CMAKE_CXX_FLAGS (use Release or -O2 [-march=native]; see README).
target_compile_options(bench_libbid_vs_d128 PRIVATE -fwrapv)
target_include_directories(bench_libbid_vs_d128 PRIVATE "${MPDECIMAL_DIR}")
target_link_libraries(bench_libbid_vs_d128 PRIVATE core benchmark::benchmark "${LIBBID_A}" decquad "${MPDEC_A}")
# `core` brings its PUBLIC include dirs (D128.h etc.) and the primitive lib + m.

# --- swept-corpus dump tool (cross-port sweep, step 1) -----------------------
# Standalone: re-uses the band generators (bid_inputs.cpp) + libbid's
# __bid128_to_string only — no decQuad/mpd/core. Emits the canonical-string

# --- corpus round-trip verifier (losslessness gate) --------------------------
# Proves the emitted strings re-parse to the identical BID via the REAL C engine
# parser (d128_parse), certifying the ship-strings architecture. Links `core`.
add_executable(verify_corpus verify_corpus.cpp bid_inputs.cpp)
target_compile_features(verify_corpus PRIVATE cxx_std_20)
target_compile_options(verify_corpus PRIVATE -fwrapv)
target_link_libraries(verify_corpus PRIVATE core "${LIBBID_A}")


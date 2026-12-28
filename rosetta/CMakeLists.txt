# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT

# The Rosetta conformance harness (Rosetta.md). Test infrastructure that runs
# the shared corpora through one dispatch+reconcile core; links the core
# decimal128 layer. Regime-exempt test code, but kept in the portable subset so
# it mirrors the Swift/Java/Kotlin harnesses.
#
# What it runs is data in the resources submodule (resources/rosetta: files.index,
# <source>.map, <source>.skip, runner.exclude, expected.tsv; RosettaShared.c),
# not tables in this port (RosettaHarnessAlignmentWorkOrder.md).
set(ROSETTA_DATA_DIR "${CMAKE_SOURCE_DIR}/resources/rosetta")

set(ROSETTA_SOURCES
    src/RosettaText.c
    src/RosettaCanonicalOp.c
    src/RosettaCase.c
    src/RosettaRender.c
    src/RosettaDialect.c
    src/RosettaNative.c
    src/RosettaFptest.c
    src/RosettaIntel.c
    src/RosettaIntelNormalize.c
    src/RosettaDectest.c
    src/RosettaDispatch.c
    src/RosettaCompare.c
    src/RosettaSiblings.c
    src/RosettaRunner.c
    src/RosettaShared.c
    src/RosettaReport.c
)
add_library(rosetta ${ROSETTA_SOURCES})
target_include_directories(rosetta PUBLIC include)
target_link_libraries(rosetta PUBLIC core)
target_compile_options(rosetta PRIVATE ${DECIMAL128C_WARN_FLAGS})
target_compile_definitions(rosetta PRIVATE VERIFY_ENABLED=1 ROSETTA_DATA_DIR="${ROSETTA_DATA_DIR}")

# Public-API ("wrapper") variant: the identical harness, but the dispatch arm
# resolves the entire numeric API through the public umbrella header
# (decimal128.h) via -DROSETTA_PUBLIC_API, and it reports as the `wrapper`
# runner. test_wrapper_rosetta runs the same corpora against this library, so a
# green run proves the curated public surface is complete enough to drive the
# whole corpus -- the C analogue of the Swift/Kotlin/Java/Rust WrapperRosetta
# (no source copied).
add_library(rosetta_pub ${ROSETTA_SOURCES})
target_include_directories(rosetta_pub PUBLIC include)
target_link_libraries(rosetta_pub PUBLIC core)
target_compile_options(rosetta_pub PRIVATE ${DECIMAL128C_WARN_FLAGS})
target_compile_definitions(rosetta_pub PRIVATE VERIFY_ENABLED=1 ROSETTA_PUBLIC_API
    ROSETTA_DATA_DIR="${ROSETTA_DATA_DIR}")

# --- tests ---
# Golden transcendental oracle (bit-exact Kotlin ln/log10/exp/exp10 vectors).
add_executable(test_golden_logexp tests/test_golden_logexp.c)
target_link_libraries(test_golden_logexp PRIVATE rosetta)
target_compile_definitions(test_golden_logexp PRIVATE VERIFY_ENABLED=1
    GOLDEN_DIR="${CMAKE_SOURCE_DIR}/resources/rosetta/golden")
add_test(NAME test_golden_logexp COMMAND test_golden_logexp)

# D48 gap lines: every line the native files record as one D48 got wrong
# (`// gap:` / `// pow-cohort:` / `// compound-1+x:`) gives its correct
# result, bit for bit: C has no D48.
add_executable(test_d48_gap_lines tests/test_d48_gap_lines.c)
target_link_libraries(test_d48_gap_lines PRIVATE rosetta)
target_compile_definitions(test_d48_gap_lines PRIVATE VERIFY_ENABLED=1
    NATIVE_DIR="${CMAKE_SOURCE_DIR}/resources/rosetta/native")
add_test(NAME test_d48_gap_lines COMMAND test_d48_gap_lines)

# Decimal64 (DPD) decode oracle: d128_from_dpd64 vs the Cowlishaw telco corpus,
# which stores each duration both as a dpd64 word (.testr/.1e6r) and as a plain
# big-endian uint64 integer (.testb/.1e6b). The 1e6 pair is optional (skipped if
# absent). Small pair alone checks 10 records; with the 1e6 pair, 1,000,010.
add_executable(test_dpd64_telco tests/test_dpd64_telco.c)
target_link_libraries(test_dpd64_telco PRIVATE rosetta)
target_compile_definitions(test_dpd64_telco PRIVATE VERIFY_ENABLED=1
    TELCO_DIR="${CMAKE_SOURCE_DIR}/resources/telco")
add_test(NAME test_dpd64_telco COMMAND test_dpd64_telco)

# BID / DPD 128 codec round trips, known vectors and the hex parsers.
foreach(t test_bid128_round_trip test_dpd128_round_trip)
    add_executable(${t} tests/${t}.c)
    target_link_libraries(${t} PRIVATE rosetta)
    target_compile_definitions(${t} PRIVATE VERIFY_ENABLED=1)
    add_test(NAME ${t} COMMAND ${t})
endforeach()

# The shared run set loads, every include value names a CanonicalOp, and the
# dectest parser's own scope rules equal dectest.map's (R-2).
add_executable(test_rosetta_coverage tests/test_rosetta_coverage.c)
target_link_libraries(test_rosetta_coverage PRIVATE rosetta)
target_compile_definitions(test_rosetta_coverage PRIVATE VERIFY_ENABLED=1)
add_test(NAME test_rosetta_coverage COMMAND test_rosetta_coverage)

# Parser smoke tests, the native dialect through the core dispatch, and the
# shared corpora's reachability.
# native_corpus_select (NativeCorpus.cmake) on scratch index/exclude files,
# driven through `cmake -P` (POSIX popen).
if(NOT WIN32)
    add_executable(test_native_corpus tests/test_native_corpus.c)
    target_compile_definitions(test_native_corpus PRIVATE
        CMAKE_COMMAND="${CMAKE_COMMAND}"
        NATIVE_CORPUS_CMAKE="${CMAKE_CURRENT_SOURCE_DIR}/NativeCorpus.cmake"
        NATIVE_CORPUS_PROBE="${CMAKE_CURRENT_SOURCE_DIR}/tests/native_corpus_probe.cmake"
        NATIVE_SCRATCH_DIR="${CMAKE_CURRENT_BINARY_DIR}"
        ROSETTA_DATA_DIR="${ROSETTA_DATA_DIR}")
    add_test(NAME test_native_corpus COMMAND test_native_corpus)
endif()

foreach(t test_rosetta_parsers test_rosetta_native test_resource_load)
    add_executable(${t} tests/${t}.c)
    target_link_libraries(${t} PRIVATE rosetta)
    target_compile_definitions(${t} PRIVATE VERIFY_ENABLED=1 ROSETTA_DATA_DIR="${ROSETTA_DATA_DIR}")
    add_test(NAME ${t} COMMAND ${t})
endforeach()

# --- the corpus runners -------------------------------------------------------
# test_rosetta_runner (core) and test_wrapper_rosetta (public API, runner `wrapper`), one
# source per ctest for dectest, fptest, Intel and cairo (every file files.index lists),
# one ctest per native file (native.index minus this runner's native.exclude
# lines, NativeCorpus.cmake), and a native selection check. Every file's counts
# must equal its expected.tsv row; no case may fail.
include(${CMAKE_CURRENT_SOURCE_DIR}/NativeCorpus.cmake)

add_executable(test_rosetta_runner tests/test_rosetta_runner.c)
target_link_libraries(test_rosetta_runner PRIVATE rosetta)
target_compile_definitions(test_rosetta_runner PRIVATE VERIFY_ENABLED=1 ROSETTA_DATA_DIR="${ROSETTA_DATA_DIR}")

add_executable(test_wrapper_rosetta tests/test_wrapper_rosetta.c)
target_link_libraries(test_wrapper_rosetta PRIVATE rosetta_pub)
target_compile_definitions(test_wrapper_rosetta PRIVATE VERIFY_ENABLED=1 ROSETTA_DATA_DIR="${ROSETTA_DATA_DIR}")

foreach(runner core wrapper)
    if(runner STREQUAL "core")
        set(exe test_rosetta_runner)
    else()
        set(exe test_wrapper_rosetta)
    endif()
    foreach(src dectest fptest intel cairo)
        add_test(NAME rosetta_${runner}_${src} COMMAND ${exe} ${src})
    endforeach()
    native_corpus_select("${ROSETTA_DATA_DIR}" c ${runner} native_files)
    add_test(NAME rosetta_${runner}_native_selection COMMAND ${exe} native --selection ${native_files})
    foreach(f IN LISTS native_files)
        add_test(NAME rosetta_${runner}_native_${f} COMMAND ${exe} native ${f})
    endforeach()
endforeach()

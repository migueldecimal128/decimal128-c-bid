# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# Transcendental microbenchmark (D48CWorkOrder.md C-7). Inputs come from the
# decimal128-resources submodule (d48/bench_pool.txt), located via the
# CMake-injected TRANSC_RESOURCES_DIR. Measure in a Release build with
# -DVERIFY_ENABLED=0 and ThinLTO (see README.md here).
add_executable(transc_bench transc_bench.c)
target_link_libraries(transc_bench PRIVATE core)
target_compile_definitions(transc_bench PRIVATE
    TRANSC_RESOURCES_DIR="${CMAKE_SOURCE_DIR}/resources")

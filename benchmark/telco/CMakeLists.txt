# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT

# Standalone telco benchmark (Cowlishaw). Input comes from the decimal128-resources
# submodule at the repo root, located via the CMake-injected TELCO_RESOURCES_DIR.
add_executable(telco_d128 telco_d128.c)
target_link_libraries(telco_d128 PRIVATE core)
target_compile_definitions(telco_d128 PRIVATE
    TELCO_RESOURCES_DIR="${CMAKE_SOURCE_DIR}/resources")

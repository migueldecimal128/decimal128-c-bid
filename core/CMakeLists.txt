# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT

# The core decimal128 layer (XPlatformCoreArchitecture). Value-return structs,
# no heap; built on the primitive arithmetic layer, which it links for the
# verify/impossible mechanism, the Residue type, and the pow10/seam tables.
add_library(core
    src/Round.c
    src/Round05Up.c
    src/Flags.c
    src/D128.c
    src/D128CodecBid.c
    src/D128CodecDpd.c
    src/Context.c
    src/DivPow10.c
    src/Finalize.c
    src/D128Parse.c
    src/Ascii4Digits.c
    src/BExpMinMax.c
    src/D128ArithCompare.c
    src/D128ArithAdd.c
    src/D128ArithSub.c
    src/D128ArithMul.c
    src/D128ArithDiv.c
    src/D128ArithFma.c
    src/D128ToIntegral.c
    src/D128LogBScaleB.c
    src/U256Sqrt.c
    src/D128StripTrailingZeros.c
    src/D128HashKey.c
    src/D128Sqrt.c
    src/D128RSqrt.c
    src/D128Hypot.c
    src/D128Hyperbolic.c
    src/FixedPointHyperbolic.c
    src/D128Trig.c
    src/D128TrigPi.c
    src/D128InverseTrig.c
    src/FixedPointTrig.c
    src/Base2FloatKernel.c
    src/D128TotalOrder.c
    src/D128CtxMinMax.c
    src/D128MinMax.c
    src/D128NextUpDown.c
    src/IntegerParsePrint.c
    src/D128Print.c
    src/D128Log.c
    src/D128Exp.c
    src/D128Pown.c
    src/D128Pow.c
    src/D128Powr.c
    src/D128PowFixedPoint.c
    src/FixedPointElementary.c
    src/D128Compound.c
    src/MultiPrecisionElementary.c
    src/D128Rootn.c
    src/D128LogP1ExpM1.c
    src/BasicFinance.c
)
target_include_directories(core PUBLIC include)
target_link_libraries(core PUBLIC primitive)
if(NOT WIN32)
    target_link_libraries(core PUBLIC m) # libm: sqrt() in U256Sqrt; on the MSVC CRT it is built in
endif()
target_compile_options(core PRIVATE ${DECIMAL128C_WARN_FLAGS})
# VERIFY_ENABLED defaults to 1 via Verify.h; respect a user-supplied override
# (e.g., -DCMAKE_C_FLAGS="-DVERIFY_ENABLED=0") from the bench build.

# --- tests ---
# Pure-logic tests -- no GMP oracle needed.
foreach(t test_round_and_finalize128 test_round_and_finalize256 test_round_up test_round05_up test_bid64_decode test_dpd64_decode
         test_bexp_min_max test_d128_sqrt test_fits_int64 test_to_uint64 test_non_finite_payload test_parse_residual
         test_finance test_nan_paren_payload test_quantize_rnd
         test_decimal128_wrapper test_quiet_comparison test_compare_family test_finance_wrapper test_hash
         test_from_int64_qexp test_quantize_coarser test_format_8_digit_path test_d128_accessors test_d128_noncanonical_sweep
         test_d128_canonicalize)
    add_executable(${t} tests/${t}.c)
    target_link_libraries(${t} PRIVATE core)
    target_compile_definitions(${t} PRIVATE VERIFY_ENABLED=1)
    add_test(NAME ${t} COMMAND ${t})
endforeach()

# Result digests against resources/rosetta/digests.tsv (PortParityCheckWorkOrder.md, C1).
add_executable(test_result_digest tests/test_result_digest.c)
target_link_libraries(test_result_digest PRIVATE core)
target_compile_definitions(test_result_digest PRIVATE VERIFY_ENABLED=1 DIGEST_RESOURCES_DIR="${CMAKE_SOURCE_DIR}/resources")
add_test(NAME test_result_digest COMMAND test_result_digest)


# GMP-oracle tests: the divPow10 dispatch is validated against libgmp (the same
# big-integer oracle the primitive layer uses).
find_path(GMP_INCLUDE_DIR gmp.h HINTS /opt/homebrew/opt/gmp/include /usr/local/opt/gmp/include)
find_library(GMP_LIBRARY NAMES gmp HINTS /opt/homebrew/opt/gmp/lib /usr/local/opt/gmp/lib)
if(GMP_LIBRARY) # skipped where libgmp is unavailable (e.g. the MSVC Windows CI)
foreach(t test_div_pow10_recip_mul192 test_u256_div_pow10)
    add_executable(${t} tests/${t}.c)
    target_link_libraries(${t} PRIVATE core ${GMP_LIBRARY})
    target_include_directories(${t} PRIVATE ${GMP_INCLUDE_DIR})
    target_compile_definitions(${t} PRIVATE VERIFY_ENABLED=1)
    add_test(NAME ${t} COMMAND ${t})
endforeach()
endif() # GMP_LIBRARY

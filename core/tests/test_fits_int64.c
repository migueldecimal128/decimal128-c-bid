// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Range predicates d128_fitsInt64 / d128_fitsUInt64 (rounding-independent,
// conservative closed-interval semantics). See D128ToIntegral.c.

#include "core_test.h"
#include "D128ToIntegral.h"

static void expectAll(bool (*f)(D128), bool want, const char *const *inputs, size_t n) {
    for (size_t i = 0; i < n; i++) { CHECK(f(dec(inputs[i])) == want, "%s: want %d", inputs[i], want); }
}

#define EXPECT_ALL(f, want, ...)                                                     \
    do {                                                                             \
        const char *const in[] = {__VA_ARGS__};                                      \
        expectAll(f, want, in, sizeof in / sizeof in[0]);                            \
    } while (0)

static void test_fitsInt64_inRange(void) {
    EXPECT_ALL(d128_fitsInt64, true, "0", "1", "-1",
               "3.7", "-3.7",           // range only, not integrality
               "1E-10",                 // tiny nonzero
               "9223372036854775807",   // INT64_MAX exactly
               "-9223372036854775808"); // INT64_MIN exactly
}

static void test_fitsInt64_outOfRange(void) {
    EXPECT_ALL(d128_fitsInt64, false,
               "9223372036854775808",   // INT64_MAX + 1
               "-9223372036854775809",  // INT64_MIN - 1
               "9223372036854775807.5", // conservative: real value > max
               "18446744073709551615",  // UINT64_MAX (> INT64_MAX)
               "1E100");
}

static void test_fitsInt64_nonFinite(void) { EXPECT_ALL(d128_fitsInt64, false, "NaN", "Infinity", "-Infinity"); }

static void test_fitsUInt64_inRange(void) {
    EXPECT_ALL(d128_fitsUInt64, true, "0",
               "-0", // negative zero converts to 0
               "1", "3.7",
               "9223372036854775808",   // > INT64_MAX, fits UInt64
               "18446744073709551615"); // UINT64_MAX exactly
}

static void test_fitsUInt64_rejectsNegativeAndOverflow(void) {
    EXPECT_ALL(d128_fitsUInt64, false, "-1",
               "-0.3",                   // negative nonzero, even though trunc -> 0
               "18446744073709551616",   // UINT64_MAX + 1
               "18446744073709551615.5", // conservative
               "NaN", "Infinity");
}

int main(void) {
    test_fitsInt64_inRange();
    test_fitsInt64_outOfRange();
    test_fitsInt64_nonFinite();
    test_fitsUInt64_inRange();
    test_fitsUInt64_rejectsNegativeAndOverflow();
    return finish("test_fits_int64");
}

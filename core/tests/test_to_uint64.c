// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// d128_toUInt64TowardZero_ctxnull: truncate toward zero to uint64; returns 0 and
// raises invalidOperation out of [0, UINT64_MAX]. Quiet on a discarded fraction
// (the non-exact toward-zero form, mirroring d128_toInt64TowardZero_ctxnull).
// See D128ToIntegral.c.

#include "core_test.h"
#include "Context.h"
#include "D128ToIntegral.h"

static uint64_t u(const char *s) { return d128_toUInt64TowardZero_ctxnull(dec(s), NULL); }

static void test_toUInt64_valid(void) {
    CHECK(u("0") == 0, "0");
    CHECK(u("-0") == 0, "-0 -> 0");
    CHECK(u("1") == 1, "1");
    CHECK(u("3.7") == 3, "3.7 truncates toward zero");
    CHECK(u("-0.3") == 0, "(-1, 0] -> 0");
    CHECK(u("255") == 255, "255");
    CHECK(u("1E3") == 1000, "coeff × 10^qExp");
    CHECK(u("9223372036854775807") == 9223372036854775807ULL, "INT64_MAX");
    CHECK(u("9223372036854775808") == 9223372036854775808ULL, "> INT64_MAX, valid unsigned");
    CHECK(u("10000000000000000000") == 10000000000000000000ULL, "1e19 < 2^64");
    CHECK(u("18446744073709551615") == 18446744073709551615ULL, "UINT64_MAX");
    CHECK(u("18446744073709551615.9") == 18446744073709551615ULL, "truncates to max");
}

static void test_toUInt64_invalid_returnsZeroAndSignals(void) {
    const char *cases[] = {"-1", "-3.7", "18446744073709551616", "1E20", "1E100", "NaN", "Infinity", "-Infinity"};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        Flags flags = flags_make();
        Context ctx = context_ieee754(&flags);
        CHECK(d128_toUInt64TowardZero_ctxnull(dec(cases[i]), &ctx) == 0, "%s: expected 0 sentinel", cases[i]);
        CHECK(context_isSet(&ctx, EXC754_INVALID_OPERATION), "%s: expected invalidOperation", cases[i]);
    }
}

static void test_toUInt64_inRangeDoesNotSignalInvalid(void) {
    Flags flags = flags_make();
    Context ctx = context_ieee754(&flags);
    (void)d128_toUInt64TowardZero_ctxnull(dec("18446744073709551615"), &ctx);
    (void)d128_toUInt64TowardZero_ctxnull(dec("3.7"), &ctx); // fraction discarded quietly
    CHECK(!context_isSet(&ctx, EXC754_INVALID_OPERATION), "in-range raised invalidOperation");
}

int main(void) {
    test_toUInt64_valid();
    test_toUInt64_invalid_returnsZeroAndSignals();
    test_toUInt64_inRangeDoesNotSignalInvalid();
    return finish("test_to_uint64");
}

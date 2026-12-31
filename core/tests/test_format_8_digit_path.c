// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include <inttypes.h>
#include <stdlib.h>

#include "D128LogBScaleB.h"
#include "D128NonComputational.h"
#include "core_test.h"

// The 8-digit path of d128_format (a coefficient below 10^8, qExp from -6 to 0, auto
// and engineering styles) against the general writer (renderDecimalFull), text and
// length.

// Compares d128_format with renderDecimalFull for each coefficient, at every qExp from
// -7 to 1 (the range and one past each end), both signs, auto and engineering; returns
// the number of values checked.
static long compare(const int64_t *coefficients, int count) {
    static const int styles[2] = {FORMAT_AUTO, FORMAT_ENGINEERING};
    char want[64], got[64];
    long checked = 0;
    int reported = 0;
    for (int si = 0; si < 2; si++) {
        int style = styles[si];
        for (int qExp = -7; qExp <= 1; qExp++) {
            for (int i = 0; i < count; i++) {
                int64_t c = coefficients[i];
                D128 plus = d128_fromInt64QExp_ctxnull(c, qExp, NULL);
                for (int sign = 0; sign < 2; sign++) {
                    D128 x = d128_negateIf(plus, sign == 1);
                    int n = renderDecimalFull(want, x, style);
                    int m = d128_format(got, x, style);
                    if ((m != n || strcmp(got, want) != 0) && reported < 20) {
                        reported++;
                        CHECK(false, "style %d c %" PRId64 " qExp %d sign %d: want %s, format %s (%d)",
                              style, c, qExp, sign, want, got, m);
                    }
                    checked++;
                }
            }
        }
    }
    return checked;
}

static void test_everyCoefficientBelow200000(void) {
    int count = 200000;
    int64_t *coefficients = malloc((size_t)count * sizeof *coefficients);
    for (int i = 0; i < count; i++) { coefficients[i] = i; }
    long checked = compare(coefficients, count);
    CHECK(checked == 200000L * 9 * 2 * 2, "checked %ld values", checked);
    free(coefficients);
}

// The edges of each power of ten to 10^9, and pseudo-random coefficients below 10^8.
static void test_powerOfTenEdgesAndRandomCoefficients(void) {
    int64_t *coefficients = malloc((size_t)(10 * 7 + 100000) * sizeof *coefficients);
    int n = 0;
    int64_t p = 1;
    for (int k = 0; k <= 9; k++) {
        for (int d = -3; d <= 3; d++) {
            if (p + d >= 0) { coefficients[n++] = p + d; }
        }
        p *= 10;
    }
    uint64_t r = UINT64_C(0x9E3779B97F4A7C15);
    for (int i = 0; i < 100000; i++) {
        r ^= r << 13;
        r ^= r >> 7;
        r ^= r << 17;
        coefficients[n++] = (int64_t)(r % 100000000u);
    }
    compare(coefficients, n);
    free(coefficients);
}

int main(void) {
    test_everyCoefficientBelow200000();
    test_powerOfTenEdgesAndRandomCoefficients();
    return finish("test_format_8_digit_path");
}

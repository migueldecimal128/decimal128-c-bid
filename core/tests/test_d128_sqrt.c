// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// d128_sqrt — IEEE 754-2019 §5.4.1 squareRoot.
//
// The value/flags coverage — exact perfect squares, the special non-finite /
// negative dispatch, and the correctly-rounded reference table — lives as
// native Rosetta cases (sqrt.txt). What remains here is structural, not an
// (op, operands, result) tuple: the directed-rounding bracket property over a
// large pseudo-random sweep. (root−1ulp)² rounded toward zero and (root+1ulp)²
// rounded toward +∞ must straddle the radicand. Directed rounding only widens
// the bracket, so a correctly-rounded root never false-fails; a root off by
// >1 ulp is still caught.

#include "core_test.h"
#include "Comparison754.h"
#include "D128ArithCompare.h"
#include "D128ArithMul.h"
#include "D128NextUpDown.h"
#include "D128Sqrt.h"

// A correctly-rounded sqrt s of r satisfies (s−1ulp)² ≤ r ≤ (s+1ulp)². The
// squares are rounded *outward* (minus toward zero, plus toward +∞) so the
// bracket only ever widens.
static void bracket(const char *s) {
    D128 radicand = dec(s);
    D128 root = d128_sqrt_tte(radicand);
    D128 minus = d128_nextDown_ctxnull(root, NULL);
    D128 minusSquared = d128_multiply_rnd(minus, minus, ROUND_TOWARD_ZERO);
    D128 plus = d128_nextUp_ctxnull(root, NULL);
    D128 plusSquared = d128_multiply_rnd(plus, plus, ROUND_TOWARD_POSITIVE);
    // "≤" is LT or EQ, i.e. compare code ≤ CMP754_EQ (excludes GT, UNORDERED).
    CHECK(d128_cmp754Quiet(minusSquared, radicand) <= CMP754_EQ, "sqrt too high for %s: root=%s", s, fmt(root, FORMAT_AUTO));
    CHECK(d128_cmp754Quiet(radicand, plusSquared) <= CMP754_EQ, "sqrt too low for %s: root=%s", s, fmt(root, FORMAT_AUTO));
}

static void test_testBracketFixed(void) {
    const char *cases[] = {
        "1", "2", "3", "4", "5", "7", "11", "1.5", "0.5", "0.25",
        "1E-100", "1E+100", "1E-6000", "1E+6000", "7E-5000", "3E+5000",
        "1234567890123456789012345678901234",
        "9999999999999999999999999999999999",
        "1000000000000000000000000000000000",
        "9.999999999999999999999999999999999E+6144", "1E-6143",
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) { bracket(cases[i]); }
}

static void test_testBracketPseudoRandom(void) {
    // Deterministic LCG — reproducible, no clock/random dependency.
    uint64_t state = 0x2545F4914F6CDD1DULL;
#define NEXT() (state = state * 6364136223846793005ULL + 1442695040888963407ULL)
    for (int i = 0; i < 20000; i++) {
        char sb[64];
        int n = 0;
        int digitLen = (int)(NEXT() % 34) + 1;
        sb[n++] = (char)('1' + NEXT() % 9); // 1-9
        for (int j = 1; j < digitLen; j++) { sb[n++] = (char)('0' + NEXT() % 10); } // 0-9
        int exp = (int)(NEXT() % (6111 + 6176)) - 6176;
        snprintf(sb + n, sizeof sb - (size_t)n, "E%d", exp);
        bracket(sb);
    }
#undef NEXT
}

int main(void) {
    test_testBracketFixed();
    test_testBracketPseudoRandom();
    return finish("test_d128_sqrt");
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// strip_s128sc_128: trailing decimal zeros removed up to a cap, with the count.

#include <string.h>

#include "test_util.h"
#include "U128Strip.h"

static int failures = 0;

static void stripCheckStr(const char *name, const char *c, int maxToStrip, const char *wantStripped, int wantCount) {
    mpz_t v, w;
    mpz_inits(v, w, NULL);
    mpz_set_str(v, c, 10);
    mpz_set_str(w, wantStripped, 10);
    int64_t l[2];
    mpz_get_limbs(v, l, 2);
    Stripped128StripCount r = strip_s128sc_128(l[0], l[1], maxToStrip);
    CHECK(mpz_eq_u128v(w, r.strippedDw0, r.strippedDw1), "stripped mismatch: %s", name);
    CHECK(r.stripCount == wantCount, "stripCount mismatch: %s", name);
    mpz_clears(v, w, NULL);
}

static const char *withZeros(const char *lead, int n) {
    static char buf[8][80];
    static int slot = 0;
    char *b = buf[slot++ & 7];
    strcpy(b, lead);
    memset(b + strlen(lead), '0', (size_t)n);
    b[strlen(lead) + (size_t)n] = '\0';
    return b;
}

static void test_testCase(void) {
    // Move a case to the top to debug it easily.

    // --- no trailing zeros: nothing to strip ------------------------------
    stripCheckStr("one_noZeros", "1", 10, "1", 0);
    stripCheckStr("odd_noZeros", "12345", 10, "12345", 0);
    // --- maxToStrip = 0 short-circuit -------------------------------------
    stripCheckStr("budgetZero_evenWithZeros", "1000", 0, "1000", 0);
    // --- single-digit strips (< chunk boundary) ---------------------------
    stripCheckStr("strip1", "10", 5, "1", 1);
    stripCheckStr("strip3", "123000", 5, "123", 3);
    // --- budget limits the strip count below available --------------------
    stripCheckStr("budgetCapsBelowAvailable", "1000000", 2, "10000", 2);
    // --- exactly chunk-sized strip (14 digits) ----------------------------
    stripCheckStr("strip14_exact", withZeros("1", 14), 14, "1", 14);
    // --- more than one chunk: loops twice ---------------------------------
    stripCheckStr("strip28_twoFullChunks", withZeros("7", 28), 30, "7", 28);
    // --- rem != 0 path: chunk=14 tried but residue forces tail call -------
    // Trailing zeros = 5, but stripped128's low 64 bits have many factors of 2,
    // so ntzBits >= 14. divRemPow10(14) gives rem != 0 (residue has nonzero digits
    // above the 5 trailing zeros). u64StripTrailingZeroDigits must finish the job.
    stripCheckStr("remNonzero_tailStrips5", withZeros("12345", 5), 20, "12345", 5);
    // --- budget exhausted exactly inside a chunk --------------------------
    stripCheckStr("budgetExactlyInsideChunk", withZeros("1", 20), 7, withZeros("1", 13), 7);
    // --- U128-sized values (> UINT64_MAX) ---------------------------------
    // 10^20 = 100_000_000_000_000_000_000, well above UINT64_MAX (~1.8e19).
    stripCheckStr("above_u64_strip20", withZeros("1", 20), 25, "1", 20);
    // 10^38, near the top of U128 range.
    stripCheckStr("near_u128_max_strip38", withZeros("1", 38), 38, "1", 38);
    // U128 value with leading nonzero digits and many trailing zeros.
    stripCheckStr("above_u64_mixed", withZeros("987654321", 25), 30, "987654321", 25);
}

// Reference strip: trailing zeros removed up to the cap.
static void stripCheck(mpz_t c, int maxToStrip) {
    mpz_t v, r;
    mpz_inits(v, r, NULL);
    mpz_set(v, c);
    int count = 0;
    while (count < maxToStrip && mpz_sgn(v) != 0 && mpz_divisible_ui_p(v, 10)) {
        mpz_divexact_ui(v, v, 10);
        count++;
    }
    int64_t l[2];
    mpz_get_limbs(c, l, 2);
    Stripped128StripCount s = strip_s128sc_128(l[0], l[1], maxToStrip);
    CHECK(mpz_eq_u128v(v, s.strippedDw0, s.strippedDw1), "stripped max=%d", maxToStrip);
    CHECK(s.stripCount == count, "count max=%d", maxToStrip);
    mpz_clears(v, r, NULL);
}

static void test_strip_acrossDigitsAndCaps(void) {
    const unsigned long leaders[] = {1, 7, 123, 99999, 1000000007};
    const int zeros[] = {0, 1, 2, 5, 13, 20, 30, 36};
    const int caps[] = {0, 1, 3, 8, 13, 20, 40};
    mpz_t c;
    mpz_init(c);
    for (int i = 0; i < 5; i++) {
        for (int j = 0; j < 8; j++) {
            mpz_ten(c, zeros[j]);
            mpz_mul_ui(c, c, leaders[i]);
            if (mpz_sgn(c) == 0 || mpz_sizeinbase(c, 2) > 128) { continue; } // nonzero, fits 128 bits
            for (int k = 0; k < 7; k++) { stripCheck(c, caps[k]); }
        }
    }
    mpz_clear(c);
}

static void test_strip_maxMagnitudeNoTrailingZero(void) {
    // 2^128 - 1 ends in ...455 (no trailing zero): nothing stripped.
    mpz_t c;
    mpz_init(c);
    mpz_set_u128v(c, -1, -1);
    stripCheck(c, 40);
    mpz_clear(c);
}

int main(void) {
    test_testCase();
    test_strip_acrossDigitsAndCaps();
    test_strip_maxMagnitudeNoTrailingZero();
    if (failures != 0) {
        fprintf(stderr, "test_u128_strip_trailing_zero_digits: %d failures\n", failures);
        return 1;
    }
    printf("test_u128_strip_trailing_zero_digits: OK\n");
    return 0;
}

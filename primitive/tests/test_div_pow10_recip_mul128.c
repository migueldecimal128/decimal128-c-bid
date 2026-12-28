// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Validates divPow10_q128res_128_recipmul (the single-multiply reciprocal
// kernel for U128 / 10^pow10, pow10 ∈ 1…38) against an independent GMP
// divide/mod reference. The reference is the definition of the result, so any
// disagreement is a kernel (or M/S table) defect. The random sweep is the real
// exercise of the table: large dividends are the worst case for reciprocal
// exactness.

#include "test_util.h"
#include "DivPow10RecipMul128.h"

static int failures = 0;

static void recipCheck(mpz_t x, int k, const char *label) {
    mpz_t d, q, r;
    mpz_inits(d, q, r, NULL);
    mpz_ten(d, k);
    mpz_fdiv_qr(q, r, x, d);
    int64_t l[2];
    mpz_get_limbs(x, l, 2);
    Quot128Residue got = divPow10_q128res_128_recipmul(l[0], l[1], k);
    CHECK(mpz_eq_u128v(q, got.quotDw0, got.quotDw1), "quotient mismatch [%s] k=%d", label, k);
    CHECK(got.residue == expected_residue(r, d), "residue mismatch [%s] k=%d", label, k);
    mpz_clears(d, q, r, NULL);
}

static void test_explicitEdges(void) {
    // Each residue class at k=1, plus k=0-adjacent magnitudes.
    mpz_t x;
    mpz_init(x);
    mpz_set_ui(x, 0);
    recipCheck(x, 1, "zero");
    mpz_set_ui(x, 100);
    recipCheck(x, 2, "exact_100/100");
    mpz_set_ui(x, 102);
    recipCheck(x, 2, "ltHalf_102/100");
    mpz_set_ui(x, 150);
    recipCheck(x, 2, "half_150/100");
    mpz_set_ui(x, 107);
    recipCheck(x, 2, "gtHalf_107/100");
    mpz_set_u64v(x, -1);
    recipCheck(x, 1, "u64max");
    mpz_set_u128v(x, -1, -1);
    recipCheck(x, 1, "u128max/10");
    recipCheck(x, 38, "u128max/1e38");
    // Quotient that just spills past 64 bits.
    mpz_set_ui(x, 1);
    mpz_mul_2exp(x, x, 70);
    recipCheck(x, 3, "2^70/1000");
    mpz_clear(x);
}

// Around each residue boundary m·10^k + {0, 1, half-1, half, half+1, tenK-1},
// for several multipliers m including the largest that keeps x ≤ U128.max.
// The fixed multipliers wrap past 2^128 at k = 38 (m = 3), as Swift's do.
static void test_boundariesAllK(void) {
    mpz_t tenK, half, maxM, m, base, x, u128max;
    mpz_inits(tenK, half, maxM, m, base, x, u128max, NULL);
    mpz_set_u128v(u128max, -1, -1);
    for (int k = 1; k <= 38; k++) {
        mpz_ten(tenK, k);
        mpz_fdiv_q_2exp(half, tenK, 1);
        mpz_sub(maxM, u128max, tenK);
        mpz_add_ui(maxM, maxM, 1);
        mpz_fdiv_q(maxM, maxM, tenK);
        for (int mi = 0; mi < 7; mi++) {
            switch (mi) {
            case 0: case 1: case 2: case 3: mpz_set_ui(m, (unsigned long)mi); break;
            case 4: mpz_fdiv_q_2exp(m, maxM, 1); break;
            case 5: mpz_sub_ui(m, maxM, 1); break;
            default: mpz_set(m, maxM); break;
            }
            mpz_mul(base, m, tenK);
            for (int oi = 0; oi < 6; oi++) {
                switch (oi) {
                case 0: mpz_set(x, base); break;
                case 1: mpz_add_ui(x, base, 1); break;
                case 2: mpz_add(x, base, half); mpz_sub_ui(x, x, 1); break;
                case 3: mpz_add(x, base, half); break;
                case 4: mpz_add(x, base, half); mpz_add_ui(x, x, 1); break;
                default: mpz_add(x, base, tenK); mpz_sub_ui(x, x, 1); break;
                }
                mpz_fdiv_r_2exp(x, x, 128);
                recipCheck(x, k, "boundary");
            }
        }
    }
    mpz_clears(tenK, half, maxM, m, base, x, u128max, NULL);
}

static void test_randomSweepAllK(void) {
    SplitMix64 rng = {0x123456789ABCDEF0ULL};
    mpz_t x;
    mpz_init(x);
    for (int k = 1; k <= 38; k++) {
        for (int i = 0; i < 3000; i++) {
            // Vary magnitude: mask to a random bit length so small
            // dividends are covered alongside full-width ones.
            unsigned bits = (unsigned)(splitmix_next(&rng) % 128) + 1; // 1...128
            int64_t lo = (int64_t)splitmix_next(&rng), hi = (int64_t)splitmix_next(&rng);
            mpz_set_u128v(x, lo, hi);
            mpz_fdiv_r_2exp(x, x, bits);
            recipCheck(x, k, "rand");
        }
    }
    mpz_clear(x);
}

int main(void) {
    test_explicitEdges();
    test_boundariesAllK();
    test_randomSweepAllK();
    if (failures != 0) {
        fprintf(stderr, "test_div_pow10_recip_mul128: %d failures\n", failures);
        return 1;
    }
    printf("test_div_pow10_recip_mul128: OK\n");
    return 0;
}

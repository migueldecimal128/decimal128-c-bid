// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Vector test for divPow10_q128res_256_recipmul: quotient and residue of
// x / 10^k against an exact GMP oracle, over boundary vectors and a
// deterministic random sweep, for k = 1..77.

#include "test_util.h"
#include "DivPow10RecipMul256.h"

static int failures = 0;

static void recipCheck(mpz_t x, int k) {
    mpz_t d, q, r;
    mpz_inits(d, q, r, NULL);
    mpz_ten(d, k);
    mpz_fdiv_qr(q, r, x, d);
    int64_t l[4];
    mpz_get_limbs(x, l, 4);
    Quot128Residue g = divPow10_q128res_256_recipmul(l[0], l[1], l[2], l[3], k);
    CHECK(mpz_eq_u128v(q, g.quotDw0, g.quotDw1), "quot 10^%d", k);
    CHECK(g.residue == expected_residue(r, d), "residue 10^%d", k);
    mpz_clears(d, q, r, NULL);
}

// maxQ = the largest quotient at k: < 2^128 and keeping x < 2^256.
static void maxQOf(mpz_t maxQ, int k) {
    mpz_t t;
    mpz_init(t);
    mpz_set_ui(maxQ, 1);
    mpz_mul_2exp(maxQ, maxQ, 128);
    mpz_sub_ui(maxQ, maxQ, 1);
    mpz_set_ui(t, 1);
    mpz_mul_2exp(t, t, 256);
    mpz_sub_ui(t, t, 1);
    mpz_t p;
    mpz_init(p);
    mpz_ten(p, k);
    mpz_fdiv_q(t, t, p);
    if (mpz_cmp(t, maxQ) < 0) { mpz_set(maxQ, t); }
    mpz_clears(t, p, NULL);
}

static void test_recipmul256_boundaryVectorsAllK(void) {
    // m·10^k + {0, 1, half-1, half, half+1, 10^k-1} for m in {0, 1, 2, 3,
    // maxQ/2, maxQ-1, maxQ}: maxQ is the largest quotient keeping x < 2^256
    // and < 2^128, so the top-of-range cases land exactly on the residue
    // transitions (the worst case for reciprocal exactness).
    mpz_t maxQ, powK, half, m, base, x;
    mpz_inits(maxQ, powK, half, m, base, x, NULL);
    for (int k = 1; k <= 77; k++) {
        maxQOf(maxQ, k);
        mpz_ten(powK, k);
        mpz_fdiv_q_2exp(half, powK, 1);
        for (int mi = 0; mi < 7; mi++) {
            switch (mi) {
            case 0: case 1: case 2: case 3: mpz_set_ui(m, (unsigned long)mi); break;
            case 4: mpz_fdiv_q_2exp(m, maxQ, 1); break;
            case 5: mpz_sub_ui(m, maxQ, 1); break;
            default: mpz_set(m, maxQ); break;
            }
            if (mpz_cmp(m, maxQ) > 0) { continue; }
            mpz_mul(base, m, powK);
            for (int oi = 0; oi < 6; oi++) {
                switch (oi) {
                case 0: mpz_set(x, base); break;
                case 1: mpz_add_ui(x, base, 1); break;
                case 2: mpz_add(x, base, half); mpz_sub_ui(x, x, 1); break;
                case 3: mpz_add(x, base, half); break;
                case 4: mpz_add(x, base, half); mpz_add_ui(x, x, 1); break;
                default: mpz_add(x, base, powK); mpz_sub_ui(x, x, 1); break;
                }
                if (mpz_sizeinbase(x, 2) <= 256) { recipCheck(x, k); } // keep x < 2^256
            }
        }
    }
    mpz_clears(maxQ, powK, half, m, base, x, NULL);
}

static void test_recipmul256_randomSweepAllK(void) {
    SplitMix64 rng = {0x123456789ABCDEF0ULL};
    mpz_t maxQ, powK, n, x, r, xHiK, cap;
    mpz_inits(maxQ, powK, n, x, r, xHiK, cap, NULL);
    mpz_set_ui(cap, 1);
    mpz_mul_2exp(cap, cap, 256);
    mpz_sub_ui(cap, cap, 1);
    for (int k = 1; k <= 77; k++) {
        maxQOf(maxQ, k);
        mpz_ten(powK, k);
        // x_hi for the 256-path regime: min(2^256-1, 10^k·2^128 - 1)
        mpz_mul_2exp(xHiK, powK, 128);
        mpz_sub_ui(xHiK, xHiK, 1);
        if (mpz_cmp(xHiK, cap) > 0) { mpz_set(xHiK, cap); }
        for (int i = 0; i < 300; i++) {
            // (a) q·10^k + r: guarantees the constraints and hits every residue.
            mpz_add_ui(n, maxQ, 1);
            splitmix_below(&rng, x, n);
            mpz_mul(x, x, powK);
            splitmix_below(&rng, r, powK);
            mpz_add(x, x, r);
            if (mpz_cmp(x, cap) <= 0) { recipCheck(x, k); }
            // (b) a uniform full-range x (exercises hi != 0, the 256-path)
            mpz_add_ui(n, xHiK, 1);
            splitmix_below(&rng, x, n);
            recipCheck(x, k);
        }
    }
    mpz_clears(maxQ, powK, n, x, r, xHiK, cap, NULL);
}

int main(void) {
    test_recipmul256_boundaryVectorsAllK();
    test_recipmul256_randomSweepAllK();
    if (failures != 0) {
        fprintf(stderr, "test_div_pow10_recip_mul256: %d failures\n", failures);
        return 1;
    }
    printf("test_div_pow10_recip_mul256: OK\n");
    return 0;
}

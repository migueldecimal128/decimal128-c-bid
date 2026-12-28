// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Vector test for divPow10_q128res_192_recipmul (DivPow10RecipMul192WorkOrder.md).
//
// The 3x3 kernel is a narrowed sibling of divPow10_q128res_256_recipmul: for a
// stripped dividend A = x>>(k-1) < 2^191 it uses a 192x192->384 comba (9 macs)
// where the 4x4 uses 16. Two oracles per case: the 4x4 256-kernel (PRIMARY —
// the 192 result must be BIT-IDENTICAL), and an exact GMP x/10^k, x%10^k. The
// dispatch gate (bitLen(x) <= 190 + pow10) is exercised separately against the
// Core routing.

#include "../../primitive/tests/test_util.h"
#include "CalcBitLenDigitLen.h"
#include "DivPow10.h"
#include "DivPow10RecipMul192.h"
#include "DivPow10RecipMul256.h"

static int failures = 0;

// A = x>>(k-1) < 2^191 (the 3x3 precondition).
static bool aFits191(mpz_t x, int k) {
    mpz_t a;
    mpz_init(a);
    mpz_fdiv_q_2exp(a, x, (unsigned long)(k - 1));
    bool fits = mpz_sgn(a) == 0 || mpz_sizeinbase(a, 2) <= 191;
    mpz_clear(a);
    return fits;
}

static void recipCheck(mpz_t x, int k) {
    mpz_t d, q, r;
    mpz_inits(d, q, r, NULL);
    mpz_ten(d, k);
    mpz_fdiv_qr(q, r, x, d);
    int64_t l[4];
    mpz_get_limbs(x, l, 4);
    Quot128Residue g = divPow10_q128res_192_recipmul(l[0], l[1], l[2], l[3], k);
    CHECK(mpz_eq_u128v(q, g.quotDw0, g.quotDw1), "quot 10^%d", k);
    CHECK(g.residue == expected_residue(r, d), "residue 10^%d", k);
    // PRIMARY: bit-identical to the 4x4 256-kernel.
    Quot128Residue g256 = divPow10_q128res_256_recipmul(l[0], l[1], l[2], l[3], k);
    CHECK(g.quotDw0 == g256.quotDw0 && g.quotDw1 == g256.quotDw1 && g.residue == g256.residue, "3x3 != 4x4 at 10^%d", k);
    mpz_clears(d, q, r, NULL);
}

// xCap = the largest x in the kernel's valid domain: x < 2^256, quotient
// x/10^k < 2^128 (the q128res precondition), AND A = x>>(k-1) < 2^191 (the 3x3
// gate). maxQ is the matching quotient bound.
static void bounds(int k, mpz_t maxQ, mpz_t powK, mpz_t xCap) {
    mpz_t t;
    mpz_init(t);
    mpz_ten(powK, k);
    mpz_set_ui(xCap, 1);
    mpz_mul_2exp(xCap, xCap, 256);
    mpz_sub_ui(xCap, xCap, 1);
    mpz_mul_2exp(t, powK, 128);
    mpz_sub_ui(t, t, 1);
    if (mpz_cmp(t, xCap) < 0) { mpz_set(xCap, t); }
    mpz_set_ui(t, 1);
    mpz_mul_2exp(t, t, (unsigned long)(190 + k));
    mpz_sub_ui(t, t, 1);
    if (mpz_cmp(t, xCap) < 0) { mpz_set(xCap, t); }
    mpz_set_ui(maxQ, 1);
    mpz_mul_2exp(maxQ, maxQ, 128);
    mpz_sub_ui(maxQ, maxQ, 1);
    mpz_fdiv_q(t, xCap, powK);
    if (mpz_cmp(t, maxQ) < 0) { mpz_set(maxQ, t); }
    mpz_clear(t);
}

static void test_recipmul192_boundaryVectorsAllK(void) {
    // m·10^k + {0,1,half-1,half,half+1,10^k-1} for m in {0,1,2,3,maxQ/2,maxQ-1,
    // maxQ}: at large k the top of range lands A right below 2^191 (the worst
    // case for a 192-bit reciprocal) exactly on the residue transitions.
    mpz_t maxQ, powK, xCap, half, m, base, x;
    mpz_inits(maxQ, powK, xCap, half, m, base, x, NULL);
    for (int k = 1; k <= 77; k++) {
        bounds(k, maxQ, powK, xCap);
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
                if (mpz_cmp(x, xCap) <= 0 && aFits191(x, k)) { recipCheck(x, k); }
            }
        }
    }
    mpz_clears(maxQ, powK, xCap, half, m, base, x, NULL);
}

static void test_recipmul192_randomSweepAllK(void) {
    SplitMix64 rng = {0x0192019201920192ULL};
    mpz_t maxQ, powK, xCap, n, x, r;
    mpz_inits(maxQ, powK, xCap, n, x, r, NULL);
    for (int k = 1; k <= 77; k++) {
        bounds(k, maxQ, powK, xCap);
        for (int i = 0; i < 300; i++) {
            // (a) q·10^k + r: hits every residue class, respects all bounds.
            mpz_add_ui(n, maxQ, 1);
            splitmix_below(&rng, x, n);
            mpz_mul(x, x, powK);
            splitmix_below(&rng, r, powK);
            mpz_add(x, x, r);
            if (mpz_cmp(x, xCap) <= 0 && aFits191(x, k)) { recipCheck(x, k); }
            // (b) a uniform x in [0, xCap] (A near 2^191 for large k)
            mpz_add_ui(n, xCap, 1);
            splitmix_below(&rng, x, n);
            if (aFits191(x, k)) { recipCheck(x, k); }
        }
    }
    mpz_clears(maxQ, powK, xCap, n, x, r, NULL);
}

// The dispatch gate: bitLen(x) <= 190 + pow10  <=>  A = x>>(pow10-1) < 2^191.
static void test_dispatch_gateEquivalence(void) {
    SplitMix64 rng = {0x0DE70DE70DE70DE7ULL};
    mpz_t two256, x;
    mpz_inits(two256, x, NULL);
    mpz_set_ui(two256, 1);
    mpz_mul_2exp(two256, two256, 256);
    for (int k = 1; k <= 77; k++) {
        for (int i = 0; i < 500; i++) {
            splitmix_below(&rng, x, two256);
            int64_t l[4];
            mpz_get_limbs(x, l, 4);
            CHECK((bitLen_int_256(l[0], l[1], l[2], l[3]) <= 190 + k) == aFits191(x, k), "gate mismatch k=%d", k);
        }
    }
    mpz_clears(two256, x, NULL);
}

// The Core dispatcher (div_256_pow10_q128res) must be correct on both sides of
// the gate: 3x3 when A < 2^191, 4x4 otherwise. Inputs have x.hi != 0 (256-path)
// and straddle the A = 2^191 threshold where it is reachable (k >= ~28).
static void test_dispatch_correctBothBranches(void) {
    SplitMix64 rng = {0x0C0FFEE0C0FFEE00ULL};
    mpz_t two128, two256m1, powK, maxQ, t, n, q, r, x;
    mpz_inits(two128, two256m1, powK, maxQ, t, n, q, r, x, NULL);
    mpz_set_ui(two128, 1);
    mpz_mul_2exp(two128, two128, 128);
    mpz_set_ui(two256m1, 1);
    mpz_mul_2exp(two256m1, two256m1, 256);
    mpz_sub_ui(two256m1, two256m1, 1);
    int took192 = 0, took256 = 0;
    for (int k = 1; k <= 77; k++) {
        mpz_ten(powK, k);
        mpz_sub_ui(maxQ, two128, 1);
        mpz_fdiv_q(t, two256m1, powK);
        if (mpz_cmp(t, maxQ) < 0) { mpz_set(maxQ, t); }
        for (int i = 0; i < 400; i++) {
            mpz_add_ui(n, maxQ, 1);
            splitmix_below(&rng, q, n);
            splitmix_below(&rng, r, powK);
            mpz_mul(x, q, powK);
            mpz_add(x, x, r);
            if (mpz_cmp(x, two128) < 0 || mpz_cmp(x, two256m1) > 0) { continue; } // x.hi != 0, < 2^256
            int64_t l[4];
            mpz_get_limbs(x, l, 4);
            Quot128Residue g = div_256_pow10_q128res((U256){l[0], l[1], l[2], l[3]}, k);
            CHECK(mpz_eq_u128v(q, g.quotDw0, g.quotDw1), "dispatch quot 10^%d", k);
            CHECK(g.residue == expected_residue(r, powK), "dispatch residue 10^%d", k);
            if (aFits191(x, k)) { took192++; } else { took256++; }
        }
    }
    CHECK(took192 > 0 && took256 > 0, "both branches exercised: 3x3 %d, 4x4 %d", took192, took256);
    mpz_clears(two128, two256m1, powK, maxQ, t, n, q, r, x, NULL);
}

int main(void) {
    test_recipmul192_boundaryVectorsAllK();
    test_recipmul192_randomSweepAllK();
    test_dispatch_gateEquivalence();
    test_dispatch_correctBothBranches();
    if (failures != 0) {
        fprintf(stderr, "test_div_pow10_recip_mul192: %d failures\n", failures);
        return 1;
    }
    printf("test_div_pow10_recip_mul192: OK\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// mulPow10 conformance (PrimitiveLayer.md Section 4.4), cross-checked against
// GMP. A product that fits 256 bits must be exact; one that does not must trap
// (a forked death test per trapping case).

#include "death_test.h"
#include "test_util.h"
#include "MulPow10.h"

static int failures = 0;

#define MAX ((int64_t)-1)

static const int64_t X128[6][2] = {{0, 0}, {1, 0}, {MAX, 0}, {MAX, MAX}, {0x0123456789ABCDEF, 0x00000000DEADBEEF}, {0, 1}};

static bool fits256(mpz_t z) { return mpz_sizeinbase(z, 2) <= 256; }

static void test_mulPow10_128_128_wrapsMod2pow128(void) {
    mpz_t e, t;
    mpz_inits(e, t, NULL);
    for (int i = 0; i < 6; i++) {
        for (int p = 0; p <= 38; p++) {
            mpz_set_u128v(e, X128[i][0], X128[i][1]);
            mpz_ten(t, p);
            mpz_mul(e, e, t);
            mpz_fdiv_r_2exp(e, e, 128);
            U128 r = mulPow10_128_128(X128[i][0], X128[i][1], p);
            CHECK(mpz_eq_u128v(e, r.dw0, r.dw1), "%d * 10^%d", i, p);
        }
    }
    mpz_clears(e, t, NULL);
}

static void test_mulPow10_256_128_fitOrTrap(void) {
    mpz_t e, t;
    mpz_inits(e, t, NULL);
    for (int i = 0; i < 6; i++) {
        for (int p = 0; p <= 77; p++) {
            mpz_set_u128v(e, X128[i][0], X128[i][1]);
            mpz_ten(t, p);
            mpz_mul(e, e, t);
            if (fits256(e)) {
                U256 r = mulPow10_256_128(X128[i][0], X128[i][1], p);
                CHECK(mpz_eq_u256v(e, r.dw0, r.dw1, r.dw2, r.dw3), "%d * 10^%d", i, p);
            } else {
                EXPECT_TRAP("mulPow10_256_128", (void)mulPow10_256_128(X128[i][0], X128[i][1], p));
            }
        }
    }
    mpz_clears(e, t, NULL);
}

static void test_mulPow10_256_256_hiZero_allPaths(void) {
    // x <= 128 bits: every path here uses an exact multiply, so fit/trap
    // is exact across the full power range.
    mpz_t e, t;
    mpz_inits(e, t, NULL);
    for (int i = 0; i < 6; i++) {
        for (int p = 0; p <= 77; p++) {
            mpz_set_u128v(e, X128[i][0], X128[i][1]);
            mpz_ten(t, p);
            mpz_mul(e, e, t);
            if (fits256(e)) {
                U256 r = mulPow10_256_256(X128[i][0], X128[i][1], 0, 0, p);
                CHECK(mpz_eq_u256v(e, r.dw0, r.dw1, r.dw2, r.dw3), "%d * 10^%d", i, p);
            } else {
                EXPECT_TRAP("mulPow10_256_256", (void)mulPow10_256_256(X128[i][0], X128[i][1], 0, 0, p));
            }
        }
    }
    mpz_clears(e, t, NULL);
}

static void test_mulPow10_256_256_wideX_smallPow_exact(void) {
    // x > 128 bits, pow <= 38: routes through exact 256x64 / 256x128.
    const U256 wide[] = {{MAX, MAX, 1, 0}, {0x1234, 0x5678, 0x9ABC, 0}, {MAX, MAX, MAX, 0}, {1, 0, 0, 1}};
    mpz_t e, t;
    mpz_inits(e, t, NULL);
    for (int i = 0; i < 4; i++) {
        U256 x = wide[i];
        for (int p = 0; p <= 38; p++) {
            mpz_set_u256v(e, x.dw0, x.dw1, x.dw2, x.dw3);
            mpz_ten(t, p);
            mpz_mul(e, e, t);
            if (fits256(e)) {
                U256 r = mulPow10_256_256(x.dw0, x.dw1, x.dw2, x.dw3, p);
                CHECK(mpz_eq_u256v(e, r.dw0, r.dw1, r.dw2, r.dw3), "wide %d * 10^%d", i, p);
            } else {
                EXPECT_TRAP("mulPow10_256_256", (void)mulPow10_256_256(x.dw0, x.dw1, x.dw2, x.dw3, p));
            }
        }
    }
    mpz_clears(e, t, NULL);
}

static void test_mulPow10_256_256_wideX_bigPow_traps(void) {
    // x > 2^128 and pow in 39..77: the product exceeds 2^256 (x >= 2^131,
    // 10^39 > 2^129), so mulPow10_256_256 must trap.
    const U256 wide[] = {{0x1234, 0x5678, 0x000000AB, 0}, {MAX, 0x00FF, 0x000F, 0}, {7, 0, 0, 1}};
    mpz_t e, t;
    mpz_inits(e, t, NULL);
    for (int i = 0; i < 3; i++) {
        U256 x = wide[i];
        for (int p = 39; p <= 77; p++) {
            mpz_set_u256v(e, x.dw0, x.dw1, x.dw2, x.dw3);
            mpz_ten(t, p);
            mpz_mul(e, e, t);
            CHECK(!fits256(e), "wide %d * 10^%d fits", i, p);
            EXPECT_TRAP("mulPow10_256_256", (void)mulPow10_256_256(x.dw0, x.dw1, x.dw2, x.dw3, p));
        }
    }
    mpz_clears(e, t, NULL);
}

int main(void) {
    test_mulPow10_128_128_wrapsMod2pow128();
    test_mulPow10_256_128_fitOrTrap();
    test_mulPow10_256_256_hiZero_allPaths();
    test_mulPow10_256_256_wideX_smallPow_exact();
    test_mulPow10_256_256_wideX_bigPow_traps();
    if (failures != 0) {
        fprintf(stderr, "test_mul_pow10: %d failures\n", failures);
        return 1;
    }
    printf("test_mul_pow10: OK\n");
    return 0;
}

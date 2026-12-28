// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// 128-bit divRem conformance (PrimitiveLayer.md D15), cross-checked against
// GMP. Divisors span < 2^64 (delegates to 128/64) and >= 2^64 (the normalized
// single-digit path), plus the x < y short-circuit.

#include "death_test.h"
#include "test_util.h"
#include "U128DivRem.h"

static int failures = 0;

static const int64_t LIMBS[8] = {0, 1, 2, -1, INT64_MIN, INT64_MAX, 0x0123456789ABCDEF, (int64_t)0xDEADBEEFCAFEBABEULL};

static void test_divRem_128x64_matchesBigInteger(void) {
    const int64_t divisors[] = {1, 2, 3, 7, 0xFFFF, 0xFFFFFFFB, 0x100000007, (int64_t)0x8000000000000001ULL, -1, (int64_t)1 << 40};
    mpz_t bx, by, q, r;
    mpz_inits(bx, by, q, r, NULL);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) {
            mpz_set_u128v(bx, LIMBS[j], LIMBS[i]);
            for (size_t k = 0; k < sizeof divisors / sizeof divisors[0]; k++) {
                Quot128Rem64 qr = divRem_q128r64_128x64(LIMBS[j], LIMBS[i], divisors[k]);
                mpz_set_u64v(by, divisors[k]);
                mpz_fdiv_qr(q, r, bx, by);
                CHECK(mpz_eq_u128v(q, qr.quotDw0, qr.quotDw1), "quot %d %d / %zu", i, j, k);
                CHECK(mpz_eq_limbs(r, (int64_t[]){qr.remDw0}, 1), "rem %d %d %% %zu", i, j, k);
            }
        }
    }
    mpz_clears(bx, by, q, r, NULL);
}

static void test_divRem_128x128_matchesBigInteger(void) {
    const int64_t divisors[][2] = {
        {1, 0}, {7, 0}, {-1, 0},                // < 2^64
        {0, 1}, {1, 1}, {-1, -1},               // >= 2^64
        {0x1, INT64_MIN},                       // top bit set, s == 0
        {0xCAFEBABE, 0x00000000DEADBEEF},       // mid-range >= 2^64
        {3, 5},
    };
    mpz_t bx, by, q, r;
    mpz_inits(bx, by, q, r, NULL);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) {
            mpz_set_u128v(bx, LIMBS[j], LIMBS[i]);
            for (size_t k = 0; k < sizeof divisors / sizeof divisors[0]; k++) {
                Quot128Rem128 qr = divRem_q128r128_128x128(LIMBS[j], LIMBS[i], divisors[k][0], divisors[k][1]);
                mpz_set_u128v(by, divisors[k][0], divisors[k][1]);
                mpz_fdiv_qr(q, r, bx, by);
                CHECK(mpz_eq_u128v(q, qr.quotDw0, qr.quotDw1), "quot %d %d / %zu", i, j, k);
                CHECK(mpz_eq_u128v(r, qr.remDw0, qr.remDw1), "rem %d %d %% %zu", i, j, k);
            }
        }
    }
    mpz_clears(bx, by, q, r, NULL);
}

static void test_divisionByZeroTraps(void) {
    EXPECT_TRAP("128/64 by zero", (void)divRem_q128r64_128x64(1, 2, 0));
    EXPECT_TRAP("128/128 by zero", (void)divRem_q128r128_128x128(1, 2, 0, 0));
}

int main(void) {
    test_divRem_128x64_matchesBigInteger();
    test_divRem_128x128_matchesBigInteger();
    test_divisionByZeroTraps();
    if (failures != 0) {
        fprintf(stderr, "test_u128_div_rem: %d failures\n", failures);
        return 1;
    }
    printf("test_u128_div_rem: OK\n");
    return 0;
}

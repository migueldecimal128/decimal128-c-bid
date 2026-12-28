// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// U256 shifts, cross-checked against GMP.

#include "test_util.h"
#include "U256.h"

static int failures = 0;

#define MAX ((int64_t)-1)

static const U256 S[5] = {
    {0, 0, 0, 0},
    {1, 0, 0, 0},
    {MAX, MAX, MAX, MAX},
    {0x0123456789ABCDEF, (int64_t)0x89ABCDEF01234567ULL, (int64_t)0xDEADBEEFCAFEBABEULL, 0x42},
    {MAX, 0, MAX, 0},
};

static void test_shr_acrossAllBoundaries(void) {
    const int counts[] = {0, 1, 7, 63, 64, 65, 127, 128, 129, 191, 200, 255};
    mpz_t bx, e;
    mpz_inits(bx, e, NULL);
    for (int i = 0; i < 5; i++) {
        U256 x = S[i];
        mpz_set_u256v(bx, x.dw0, x.dw1, x.dw2, x.dw3);
        for (int k = 0; k < 12; k++) {
            mpz_fdiv_q_2exp(e, bx, (unsigned long)counts[k]);
            U256 r = shr_256_256(x.dw0, x.dw1, x.dw2, x.dw3, counts[k]);
            CHECK(mpz_eq_u256v(e, r.dw0, r.dw1, r.dw2, r.dw3), "shr %d by %d", i, counts[k]);
        }
    }
    mpz_clears(bx, e, NULL);
}

static void test_shl1_and_shr1(void) {
    mpz_t bx, e;
    mpz_inits(bx, e, NULL);
    for (int i = 0; i < 5; i++) {
        U256 x = S[i];
        mpz_set_u256v(bx, x.dw0, x.dw1, x.dw2, x.dw3);
        mpz_mul_2exp(e, bx, 1);
        mpz_fdiv_r_2exp(e, e, 256);
        U256 l = shl1_256_256(x.dw0, x.dw1, x.dw2, x.dw3);
        CHECK(mpz_eq_u256v(e, l.dw0, l.dw1, l.dw2, l.dw3), "shl1 %d", i);
        mpz_fdiv_q_2exp(e, bx, 1);
        U256 r = shr1_256_256(x.dw0, x.dw1, x.dw2, x.dw3);
        CHECK(mpz_eq_u256v(e, r.dw0, r.dw1, r.dw2, r.dw3), "shr1 %d", i);
    }
    mpz_clears(bx, e, NULL);
}

int main(void) {
    test_shr_acrossAllBoundaries();
    test_shl1_and_shr1();
    if (failures != 0) {
        fprintf(stderr, "test_u256_shift: %d failures\n", failures);
        return 1;
    }
    printf("test_u256_shift: OK\n");
    return 0;
}

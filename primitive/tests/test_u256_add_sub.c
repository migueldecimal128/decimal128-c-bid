// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// U256 add/sub/subAbs conformance (PrimitiveLayer.md Section 4.2),
// cross-checked against GMP. Trapping ops are checked both for the in-range
// result and for the overflow/underflow abort (a forked death test per
// trapping case).

#include "death_test.h"
#include "test_util.h"
#include "U256AddSub.h"

static int failures = 0;

#define MAX ((int64_t)-1)

static const U256 S[8] = {
    {0, 0, 0, 0},
    {1, 0, 0, 0},
    {MAX, 0, 0, 0},
    {MAX, MAX, 0, 0},
    {MAX, MAX, MAX, 0},
    {MAX, MAX, MAX, MAX},
    {0x0123456789ABCDEF, (int64_t)0x89ABCDEF01234567ULL, (int64_t)0xDEADBEEFCAFEBABEULL, 1},
    {INT64_MIN, INT64_MIN, INT64_MIN, INT64_MIN},
};

static bool fits256(mpz_t z) { return mpz_sizeinbase(z, 2) <= 256; }

static void test_add_256x256_andOverflowTrap(void) {
    mpz_t bx, by, e;
    mpz_inits(bx, by, e, NULL);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) {
            U256 x = S[i], y = S[j];
            mpz_set_u256v(bx, x.dw0, x.dw1, x.dw2, x.dw3);
            mpz_set_u256v(by, y.dw0, y.dw1, y.dw2, y.dw3);
            mpz_add(e, bx, by);
            if (fits256(e)) {
                U256 r = add_256_256x256(x.dw0, x.dw1, x.dw2, x.dw3, y.dw0, y.dw1, y.dw2, y.dw3);
                CHECK(mpz_eq_u256v(e, r.dw0, r.dw1, r.dw2, r.dw3), "add_256_256x256 %d %d", i, j);
            } else {
                EXPECT_TRAP("add_256_256x256", (void)add_256_256x256(x.dw0, x.dw1, x.dw2, x.dw3, y.dw0, y.dw1, y.dw2, y.dw3));
            }
        }
    }
    mpz_clears(bx, by, e, NULL);
}

static void test_add_256x128_andOverflowTrap(void) {
    mpz_t bx, by, e;
    mpz_inits(bx, by, e, NULL);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) {
            U256 x = S[i], y = S[j];
            mpz_set_u256v(bx, x.dw0, x.dw1, x.dw2, x.dw3);
            mpz_set_u128v(by, y.dw0, y.dw1);
            mpz_add(e, bx, by);
            if (fits256(e)) {
                U256 r = add_256_256x128(x.dw0, x.dw1, x.dw2, x.dw3, y.dw0, y.dw1);
                CHECK(mpz_eq_u256v(e, r.dw0, r.dw1, r.dw2, r.dw3), "add_256_256x128 %d %d", i, j);
            } else {
                EXPECT_TRAP("add_256_256x128", (void)add_256_256x128(x.dw0, x.dw1, x.dw2, x.dw3, y.dw0, y.dw1));
            }
        }
    }
    mpz_clears(bx, by, e, NULL);
}

static void test_add_256x64_andOverflowTrap(void) {
    const int64_t ys[] = {0, 1, MAX, INT64_MIN};
    mpz_t bx, by, e;
    mpz_inits(bx, by, e, NULL);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 4; j++) {
            U256 x = S[i];
            mpz_set_u256v(bx, x.dw0, x.dw1, x.dw2, x.dw3);
            mpz_set_u64v(by, ys[j]);
            mpz_add(e, bx, by);
            if (fits256(e)) {
                U256 r = add_256_256x64(x.dw0, x.dw1, x.dw2, x.dw3, ys[j]);
                CHECK(mpz_eq_u256v(e, r.dw0, r.dw1, r.dw2, r.dw3), "add_256_256x64 %d %d", i, j);
            } else {
                EXPECT_TRAP("add_256_256x64", (void)add_256_256x64(x.dw0, x.dw1, x.dw2, x.dw3, ys[j]));
            }
        }
    }
    mpz_clears(bx, by, e, NULL);
}

static void test_add_128x128_neverOverflows(void) {
    mpz_t bx, by, e;
    mpz_inits(bx, by, e, NULL);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) {
            U256 x = S[i], y = S[j];
            mpz_set_u128v(bx, x.dw0, x.dw1);
            mpz_set_u128v(by, y.dw0, y.dw1);
            mpz_add(e, bx, by);
            U256 r = add_256_128x128(x.dw0, x.dw1, y.dw0, y.dw1);
            CHECK(mpz_eq_u256v(e, r.dw0, r.dw1, r.dw2, r.dw3), "add_256_128x128 %d %d", i, j);
        }
    }
    mpz_clears(bx, by, e, NULL);
}

static void test_sub_256x256_andUnderflowTrap(void) {
    mpz_t bx, by, e;
    mpz_inits(bx, by, e, NULL);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) {
            U256 x = S[i], y = S[j];
            mpz_set_u256v(bx, x.dw0, x.dw1, x.dw2, x.dw3);
            mpz_set_u256v(by, y.dw0, y.dw1, y.dw2, y.dw3);
            if (mpz_cmp(bx, by) >= 0) {
                mpz_sub(e, bx, by);
                U256 r = sub_256_256x256(x.dw0, x.dw1, x.dw2, x.dw3, y.dw0, y.dw1, y.dw2, y.dw3);
                CHECK(mpz_eq_u256v(e, r.dw0, r.dw1, r.dw2, r.dw3), "sub_256_256x256 %d %d", i, j);
            } else {
                EXPECT_TRAP("sub_256_256x256", (void)sub_256_256x256(x.dw0, x.dw1, x.dw2, x.dw3, y.dw0, y.dw1, y.dw2, y.dw3));
            }
        }
    }
    mpz_clears(bx, by, e, NULL);
}

static void subAbsCheck(mpz_t bx, mpz_t by, Diff256Swap d, int i, int j) {
    mpz_t e;
    mpz_init(e);
    mpz_sub(e, bx, by);
    mpz_abs(e, e);
    CHECK(mpz_eq_u256v(e, d.diffDw0, d.diffDw1, d.diffDw2, d.diffDw3), "|x-y| %d %d", i, j);
    CHECK(d.swap == (mpz_cmp(by, bx) > 0), "swap %d %d", i, j);
    mpz_clear(e);
}

static void test_subAbs_256x256_absAndSwap(void) {
    mpz_t bx, by;
    mpz_inits(bx, by, NULL);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) {
            U256 x = S[i], y = S[j];
            mpz_set_u256v(bx, x.dw0, x.dw1, x.dw2, x.dw3);
            mpz_set_u256v(by, y.dw0, y.dw1, y.dw2, y.dw3);
            subAbsCheck(bx, by, subAbs_d256swap_256x256(x.dw0, x.dw1, x.dw2, x.dw3, y.dw0, y.dw1, y.dw2, y.dw3), i, j);
        }
    }
    mpz_clears(bx, by, NULL);
}

static void test_subAbs_256x128_absAndSwap(void) {
    mpz_t bx, by;
    mpz_inits(bx, by, NULL);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) {
            U256 x = S[i], y = S[j];
            mpz_set_u256v(bx, x.dw0, x.dw1, x.dw2, x.dw3);
            mpz_set_u128v(by, y.dw0, y.dw1);
            subAbsCheck(bx, by, subAbs_d256swap_256x128(x.dw0, x.dw1, x.dw2, x.dw3, y.dw0, y.dw1), i, j);
        }
    }
    mpz_clears(bx, by, NULL);
}

int main(void) {
    test_add_256x256_andOverflowTrap();
    test_add_256x128_andOverflowTrap();
    test_add_256x64_andOverflowTrap();
    test_add_128x128_neverOverflows();
    test_sub_256x256_andUnderflowTrap();
    test_subAbs_256x256_absAndSwap();
    test_subAbs_256x128_absAndSwap();
    if (failures != 0) {
        fprintf(stderr, "test_u256_add_sub: %d failures\n", failures);
        return 1;
    }
    printf("test_u256_add_sub: OK\n");
    return 0;
}

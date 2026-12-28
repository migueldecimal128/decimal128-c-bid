// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// U128 vocabulary conformance (PrimitiveLayer.md Section 5), cross-checked
// against GMP as the unsigned 128-bit oracle. Operand pairs span the sign
// boundary and the carry/borrow boundary, where synthesized 128-bit arithmetic
// diverges from naive signed 64-bit work.

#include "test_util.h"
#include "U128Arith.h"
#include "U256AddSub.h"

static int failures = 0;

// Representative limbs: zero, one, max, top-bit set, and arbitrary.
static const int64_t LIMBS[8] = {0, 1, 2, -1, INT64_MIN, INT64_MAX, 0x0123456789ABCDEF, (int64_t)0xDEADBEEFCAFEBABEULL};

static U128 sample(int i) { return fromLoHi_128_64x64(LIMBS[i % 8], LIMBS[i / 8]); }

// z = (z mod 2^128), nonnegative.
static void mod128(mpz_t z) { mpz_fdiv_r_2exp(z, z, 128); }

static void test_add_sub_mul_wrapMod2pow128(void) {
    mpz_t bx, by, r;
    mpz_inits(bx, by, r, NULL);
    for (int i = 0; i < 64; i++) {
        for (int j = 0; j < 64; j++) {
            U128 x = sample(i), y = sample(j);
            mpz_set_u128v(bx, x.dw0, x.dw1);
            mpz_set_u128v(by, y.dw0, y.dw1);
            U128 a = add_128_128x128(x.dw0, x.dw1, y.dw0, y.dw1);
            mpz_add(r, bx, by);
            mod128(r);
            CHECK(mpz_eq_u128v(r, a.dw0, a.dw1), "add %d %d", i, j);
            U128 s = sub_128_128x128(x.dw0, x.dw1, y.dw0, y.dw1);
            mpz_sub(r, bx, by);
            mod128(r);
            CHECK(mpz_eq_u128v(r, s.dw0, s.dw1), "sub %d %d", i, j);
            U128 m = mul_128_128x128(x.dw0, x.dw1, y.dw0, y.dw1);
            mpz_mul(r, bx, by);
            mod128(r);
            CHECK(mpz_eq_u128v(r, m.dw0, m.dw1), "mul %d %d", i, j);
        }
    }
    mpz_clears(bx, by, r, NULL);
}

static void test_bitwise_perLimb(void) {
    mpz_t bx, by, r;
    mpz_inits(bx, by, r, NULL);
    for (int i = 0; i < 64; i++) {
        U128 x = sample(i);
        mpz_set_u128v(bx, x.dw0, x.dw1);
        for (int j = 0; j < 64; j++) {
            U128 y = sample(j);
            mpz_set_u128v(by, y.dw0, y.dw1);
            U128 a = and_128_128x128(x.dw0, x.dw1, y.dw0, y.dw1);
            mpz_and(r, bx, by);
            CHECK(mpz_eq_u128v(r, a.dw0, a.dw1), "and %d %d", i, j);
            U128 o = or_128_128x128(x.dw0, x.dw1, y.dw0, y.dw1);
            mpz_ior(r, bx, by);
            CHECK(mpz_eq_u128v(r, o.dw0, o.dw1), "or %d %d", i, j);
        }
        U128 n = not_128_128(x.dw0, x.dw1);
        mpz_set_ui(r, 1);
        mpz_mul_2exp(r, r, 128);
        mpz_sub_ui(r, r, 1);
        mpz_sub(r, r, bx);
        CHECK(mpz_eq_u128v(r, n.dw0, n.dw1), "not %d", i);
    }
    mpz_clears(bx, by, r, NULL);
}

static void test_shifts_acrossAllBoundaries(void) {
    const int counts[] = {0, 1, 7, 31, 63, 64, 65, 100, 127};
    mpz_t bx, r;
    mpz_inits(bx, r, NULL);
    for (int i = 0; i < 64; i++) {
        U128 x = sample(i);
        mpz_set_u128v(bx, x.dw0, x.dw1);
        for (int k = 0; k < 9; k++) {
            int n = counts[k];
            U128 l = shl_128_128(x.dw0, x.dw1, n);
            mpz_mul_2exp(r, bx, (unsigned long)n);
            mod128(r);
            CHECK(mpz_eq_u128v(r, l.dw0, l.dw1), "shl %d by %d", i, n);
            U128 s = shr_128_128(x.dw0, x.dw1, n);
            mpz_fdiv_q_2exp(r, bx, (unsigned long)n);
            CHECK(mpz_eq_u128v(r, s.dw0, s.dw1), "shr %d by %d", i, n);
        }
    }
    mpz_clears(bx, r, NULL);
}

static void test_cmp_isUnsignedMinusOneZeroPlusOne(void) {
    mpz_t bx, by;
    mpz_inits(bx, by, NULL);
    for (int i = 0; i < 64; i++) {
        for (int j = 0; j < 64; j++) {
            U128 x = sample(i), y = sample(j);
            mpz_set_u128v(bx, x.dw0, x.dw1);
            mpz_set_u128v(by, y.dw0, y.dw1);
            int c = mpz_cmp(bx, by);
            int want = (c < 0) ? -1 : (c > 0) ? 1 : 0;
            CHECK(cmp_int_128x128(x.dw0, x.dw1, y.dw0, y.dw1) == want, "cmp %d %d", i, j);
        }
    }
    // Spot-check the sign boundary explicitly: 2^64 vs 1.
    CHECK(cmp_int_128x128(0, 1, 1, 0) == 1, "2^64 > 1");
    CHECK(cmp_int_128x128(1, 0, 0, 1) == -1, "1 < 2^64");
    mpz_clears(bx, by, NULL);
}

static void test_isZero_fromLoHi(void) {
    CHECK(isZero_bool_128(0, 0), "zero");
    CHECK(!isZero_bool_128(1, 0), "low one");
    CHECK(!isZero_bool_128(0, 1), "high one");
    U128 v = fromLoHi_128_64x64(0xAAAA, 0xBBBB);
    CHECK(v.dw0 == 0xAAAA && v.dw1 == 0xBBBB, "fromLoHi");
}

static void test_mul64x64_isExactFullWidth(void) {
    mpz_t a, b, p;
    mpz_inits(a, b, p, NULL);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) {
            mpz_set_u64v(a, LIMBS[i]);
            mpz_set_u64v(b, LIMBS[j]);
            mpz_mul(p, a, b);
            U128 m = mul_128_64x64(LIMBS[i], LIMBS[j]);
            CHECK(mpz_eq_u128v(p, m.dw0, m.dw1), "mul_128_64x64 %d %d", i, j);
        }
    }
    mpz_clears(a, b, p, NULL);
}

static void test_subAbs_absoluteDifferenceAndSwapFlag(void) {
    mpz_t bx, by, r;
    mpz_inits(bx, by, r, NULL);
    for (int i = 0; i < 64; i++) {
        for (int j = 0; j < 64; j++) {
            U128 x = sample(i), y = sample(j);
            mpz_set_u128v(bx, x.dw0, x.dw1);
            mpz_set_u128v(by, y.dw0, y.dw1);
            Diff128Swap d = subAbs_d128swap_128x128(x.dw0, x.dw1, y.dw0, y.dw1);
            mpz_sub(r, bx, by);
            mpz_abs(r, r);
            CHECK(mpz_eq_u128v(r, d.diffDw0, d.diffDw1), "|x-y| %d %d", i, j);
            CHECK(d.swap == (mpz_cmp(by, bx) > 0), "swap == (y > x) %d %d", i, j);
        }
    }
    mpz_clears(bx, by, r, NULL);
}

int main(void) {
    test_add_sub_mul_wrapMod2pow128();
    test_bitwise_perLimb();
    test_shifts_acrossAllBoundaries();
    test_cmp_isUnsignedMinusOneZeroPlusOne();
    test_isZero_fromLoHi();
    test_mul64x64_isExactFullWidth();
    test_subAbs_absoluteDifferenceAndSwapFlag();
    if (failures != 0) {
        fprintf(stderr, "test_u128_arith: %d failures\n", failures);
        return 1;
    }
    printf("test_u128_arith: OK\n");
    return 0;
}

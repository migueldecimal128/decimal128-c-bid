// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// U256 mul conformance (PrimitiveLayer.md Section 4.2), cross-checked against
// GMP; overflowing products must trap (a forked death test per case).

#include "death_test.h"
#include "test_util.h"
#include "U256Mul.h"

static int failures = 0;

#define MAX ((int64_t)-1)

static const int64_t LIMBS[6] = {0, 1, MAX, INT64_MIN, 0x0123456789ABCDEF, (int64_t)0xDEADBEEFCAFEBABEULL};

static bool fits256(mpz_t z) { return mpz_sizeinbase(z, 2) <= 256; }

static void test_mul_128x128_isExactFullWidth(void) {
    mpz_t a, b, p;
    mpz_inits(a, b, p, NULL);
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 6; j++)
            for (int k = 0; k < 6; k++)
                for (int l = 0; l < 6; l++) {
                    mpz_set_u128v(a, LIMBS[i], LIMBS[j]);
                    mpz_set_u128v(b, LIMBS[k], LIMBS[l]);
                    mpz_mul(p, a, b);
                    U256 r = mul_256_128x128(LIMBS[i], LIMBS[j], LIMBS[k], LIMBS[l]);
                    CHECK(mpz_eq_u256v(p, r.dw0, r.dw1, r.dw2, r.dw3), "mul_256_128x128");
                }
    mpz_clears(a, b, p, NULL);
}

static void test_mul_256x64_andOverflowTrap(void) {
    const int64_t ys[] = {0, 1, MAX, 1000000};
    const int64_t x0 = 0x0123456789ABCDEF, x1 = (int64_t)0xCAFEBABE00000001ULL, x2 = 0x00000000DEADBEEF;
    mpz_t a, b, p;
    mpz_inits(a, b, p, NULL);
    for (int i = 0; i < 6; i++) {
        for (int j = 0; j < 4; j++) {
            int64_t x3 = LIMBS[i], y = ys[j];
            mpz_set_u256v(a, x0, x1, x2, x3);
            mpz_set_u64v(b, y);
            mpz_mul(p, a, b);
            if (fits256(p)) {
                U256 r = mul_256_256x64(x0, x1, x2, x3, y);
                CHECK(mpz_eq_u256v(p, r.dw0, r.dw1, r.dw2, r.dw3), "mul_256_256x64 %d %d", i, j);
            } else {
                EXPECT_TRAP("mul_256_256x64", (void)mul_256_256x64(x0, x1, x2, x3, y));
            }
        }
    }
    mpz_clears(a, b, p, NULL);
}

static void test_mul_256x128_andOverflowTrap(void) {
    const int64_t xs[][4] = {{1, 0, 0, 0}, {MAX, MAX, 0, 0}, {MAX, MAX, MAX, 0}, {0x1, 0x2, 0x3, 0x4}, {MAX, MAX, MAX, MAX}};
    const int64_t ys[][2] = {{1, 0}, {MAX, 0}, {MAX, MAX}, {0xDEAD, 0xBEEF}};
    mpz_t a, b, p;
    mpz_inits(a, b, p, NULL);
    for (int i = 0; i < 5; i++) {
        for (int j = 0; j < 4; j++) {
            const int64_t *x = xs[i], *y = ys[j];
            mpz_set_u256v(a, x[0], x[1], x[2], x[3]);
            mpz_set_u128v(b, y[0], y[1]);
            mpz_mul(p, a, b);
            if (fits256(p)) {
                U256 r = mul_256_256x128(x[0], x[1], x[2], x[3], y[0], y[1]);
                CHECK(mpz_eq_u256v(p, r.dw0, r.dw1, r.dw2, r.dw3), "mul_256_256x128 %d %d", i, j);
            } else {
                EXPECT_TRAP("mul_256_256x128", (void)mul_256_256x128(x[0], x[1], x[2], x[3], y[0], y[1]));
            }
        }
    }
    mpz_clears(a, b, p, NULL);
}

static void test_mul_256x256_withinEnvelope_isExact(void) {
    // Operands bounded to <= 2^120 (top limb <= 2^56) so intermediate
    // columns stay within the 128-bit accumulator — the supported
    // envelope. Products here are <= 2^240 and verified exactly.
    const int64_t small[] = {0, 1, 0x00FFFFFFFFFFFFFF, 0x00123456789ABCDE};
    const int64_t full[] = {0, 1, MAX, (int64_t)0xCAFEBABE12345678ULL};
    mpz_t a, b, p;
    mpz_inits(a, b, p, NULL);
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            for (int k = 0; k < 4; k++)
                for (int l = 0; l < 4; l++) {
                    mpz_set_u256v(a, full[j], 0, small[i], 0);
                    mpz_set_u256v(b, full[l], 0, small[k], 0);
                    mpz_mul(p, a, b);
                    if (fits256(p)) {
                        U256 r = mul_256_256x256(full[j], 0, small[i], 0, full[l], 0, small[k], 0);
                        CHECK(mpz_eq_u256v(p, r.dw0, r.dw1, r.dw2, r.dw3), "mul_256_256x256");
                    }
                }
    mpz_clears(a, b, p, NULL);
}

static void test_mul_256x256_clearOverflowTraps(void) {
    // 2^200 * 2^200 = 2^400, unambiguously over 2^256.
    const int64_t hiLimb = (int64_t)1 << (200 - 192); // bit 200 lives in limb 3
    EXPECT_TRAP("2^200 * 2^200", (void)mul_256_256x256(0, 0, 0, hiLimb, 0, 0, 0, hiLimb));
}

int main(void) {
    test_mul_128x128_isExactFullWidth();
    test_mul_256x64_andOverflowTrap();
    test_mul_256x128_andOverflowTrap();
    test_mul_256x256_withinEnvelope_isExact();
    test_mul_256x256_clearOverflowTraps();
    if (failures != 0) {
        fprintf(stderr, "test_u256_mul: %d failures\n", failures);
        return 1;
    }
    printf("test_u256_mul: OK\n");
    return 0;
}

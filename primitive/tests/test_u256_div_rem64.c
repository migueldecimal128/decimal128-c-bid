// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// 256 / 64 divide with remainder: a table over every divisor class, a GMP
// cross-check across all branches, and the division-by-zero trap.

#include "death_test.h"
#include "test_util.h"
#include "U256AddSub.h"
#include "U256DivRem64.h"
#include "U256Mul.h"

static int failures = 0;

static void test_testCase(void) {
    const struct {
        const char *name;
        int64_t x[4];
        uint64_t y0;
    } cases[] = {
        {"y=1, x=0", {0, 0, 0, 0}, 1ULL},
        {"y=1, x=max256", {-1, -1, -1, -1}, 1ULL},
        {"x<2^64, exact", {1000000, 0, 0, 0}, 1000ULL},
        {"x<2^64, with remainder", {1000007, 0, 0, 0}, 1000ULL},
        {"x<2^64, x==y", {12345, 0, 0, 0}, 12345ULL},
        {"x<2^64, x<y", {99, 0, 0, 0}, 100ULL},
        {"x<2^64, x==UInt64.max", {-1, 0, 0, 0}, 3ULL},
        {"pow2 y=2, x even", {(int64_t)0xFFFFFFFFFFFFFFFEULL, 0, 0, 0}, 2ULL},
        {"pow2 y=2, x odd", {(int64_t)0xFFFFFFFFFFFFFFFFULL, 0, 0, 0}, 2ULL},
        {"pow2 y=256, x spanning limbs", {(int64_t)0xDEADBEEFCAFEBABEULL, 0x12345678, 0, 0}, 256ULL},
        {"pow2 y=2^32, full 256", {-1, -1, -1, -1}, 1ULL << 32},
        {"pow2 y=2^63, x=2^136", {0, 1 << 8, 0, 0}, 1ULL << 63},
        {"x16 y=3, x=10", {10, 0, 0, 0}, 3ULL},
        {"x16 y=7, x=2^64", {0, 1, 0, 0}, 7ULL},
        {"x16 y=10, x=10^20", {0x6BC75E2D63100000, 0x5, 0, 0}, 10ULL},
        {"x16 y=65535 (max 16-bit), x=2^192", {0, 0, 0, 1}, 0xFFFFULL},
        {"x16 y=9999, x=max256", {-1, -1, -1, -1}, 9999ULL},
        {"x32 y=100003 (prime ~17 bits), x=2^64", {0, 1, 0, 0}, 100003ULL},
        {"x32 y=2^31-1 (Mersenne), x=2^128-1", {-1, -1, 0, 0}, 0x7FFFFFFFULL},
        {"x32 y=UInt32.max, x=2^256-2^192", {0, 0, 0, -1}, 0xFFFFFFFFULL},
        {"x32 y=0xDEAD_BEEF, x=max256", {-1, -1, -1, -1}, 0xDEADBEEFULL},
        {"knuth y=2^33, x=2^64", {0, 1, 0, 0}, 1ULL << 33},
        {"knuth y=2^40-5, x=2^128-ish", {0x23456789ABCDEF01, (int64_t)0xABCDEF01ULL, 0, 0}, 0xFFFFFFFFBULL},
        {"knuth y=UInt64.max, x=max256", {-1, -1, -1, -1}, UINT64_MAX},
        {"knuth y=UInt64.max-1, x=max256", {-1, -1, -1, -1}, UINT64_MAX - 1},
        {"knuth y=10^19, x=max256", {-1, -1, -1, -1}, 10000000000000000000ULL},
        {"knuth y=arbitrary 64-bit, x spanning all limbs", {0x4444444444444444, 0x3333333333333333, 0x2222222222222222, 0x1111111111111111}, 0x9E3779B97F4A7C15ULL},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const int64_t *x = cases[i].x;
        Quot256Rem64 qr = divRem_q256r64_256x64(x[0], x[1], x[2], x[3], (int64_t)cases[i].y0);
        uint64_t r = (uint64_t)qr.remDw0;
        // Remainder must be strictly less than the divisor.
        CHECK(r < cases[i].y0, "remainder >= divisor for %s", cases[i].name);
        // Round-trip invariant: q * y0 + r == x.
        U256 prod = mul_256_256x64(qr.quotDw0, qr.quotDw1, qr.quotDw2, qr.quotDw3, (int64_t)cases[i].y0);
        U256 back = add_256_256x64(prod.dw0, prod.dw1, prod.dw2, prod.dw3, (int64_t)r);
        CHECK(back.dw0 == x[0] && back.dw1 == x[1] && back.dw2 == x[2] && back.dw3 == x[3], "round-trip failed for %s", cases[i].name);
    }
}

static void test_divRem_matchesBigInteger_acrossAllBranches(void) {
    const int64_t dividends[][4] = {
        {0, 0, 0, 0},
        {12345, 0, 0, 0},
        {-1, 0, 0, 0},
        {0x0123456789ABCDEF, 0xCAFE, 0, 0},
        {-1, -1, 0, 0},
        {0x1111222233334444, 0x5555666677778888, 0xABCD, 0},
        {-1, -1, -1, 0},
        {-1, -1, -1, -1},
        {0x0123456789ABCDEF, (int64_t)0x89ABCDEF01234567ULL, (int64_t)0xFEDCBA9876543210ULL, 0x0011223344556677},
        {1, 0, 0, 1},
    };
    const int64_t divisors[] = {
        1, 2, 3, 7, 100, 1024,               // tiny / power-of-two
        65521, 0xFFFF,                       // < 2^16 (prime, max16)
        0x10000, 1000003, 0xFFFFFFFB,        // 2^16 .. < 2^32
        (int64_t)1 << 40,                    // power-of-two > 2^32
        0x100000007,                         // just over 2^32
        (int64_t)0x8000000000000001ULL,      // 64-bit, top bit set
        -1,                                  // 2^64 - 1
        7237005577332262213,                 // a 63-bit prime
    };
    mpz_t bx, by, q, r;
    mpz_inits(bx, by, q, r, NULL);
    for (size_t i = 0; i < sizeof dividends / sizeof dividends[0]; i++) {
        const int64_t *x = dividends[i];
        mpz_set_u256v(bx, x[0], x[1], x[2], x[3]);
        for (size_t j = 0; j < sizeof divisors / sizeof divisors[0]; j++) {
            Quot256Rem64 qr = divRem_q256r64_256x64(x[0], x[1], x[2], x[3], divisors[j]);
            mpz_set_u64v(by, divisors[j]);
            mpz_fdiv_qr(q, r, bx, by);
            CHECK(mpz_eq_u256v(q, qr.quotDw0, qr.quotDw1, qr.quotDw2, qr.quotDw3), "quot %zu / %zu", i, j);
            CHECK(mpz_eq_limbs(r, (int64_t[]){qr.remDw0}, 1), "rem %zu %% %zu", i, j);
        }
    }
    mpz_clears(bx, by, q, r, NULL);
}

static void test_divisionByZeroTraps(void) {
    EXPECT_TRAP("256/64 by zero", (void)divRem_q256r64_256x64(1, 2, 3, 4, 0));
}

int main(void) {
    test_testCase();
    test_divRem_matchesBigInteger_acrossAllBranches();
    test_divisionByZeroTraps();
    if (failures != 0) {
        fprintf(stderr, "test_u256_div_rem64: %d failures\n", failures);
        return 1;
    }
    printf("test_u256_div_rem64: OK\n");
    return 0;
}

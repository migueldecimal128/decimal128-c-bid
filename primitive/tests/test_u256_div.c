// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// u256DivRem128: 256 / 128 with the 128-bit remainder, over a table of
// divisor/dividend shapes and a random sweep (round-trip oracle).

#include "test_util.h"
#include "U256Div.h"

static int failures = 0;

static void divCheck(U256 x, U128 y, const char *label) {
    Quot256Rem128 qr = u256DivRem128(x, y);
    mpz_t bx, by, q, r;
    mpz_inits(bx, by, q, r, NULL);
    mpz_set_u256v(bx, x.dw0, x.dw1, x.dw2, x.dw3);
    mpz_set_u128v(by, y.dw0, y.dw1);
    mpz_set_u128v(r, qr.remDw0, qr.remDw1);
    // Remainder strictly less than divisor.
    CHECK(mpz_cmp(r, by) < 0, "remainder >= divisor for %s", label);
    // Round-trip invariant: q * y + r == x.
    mpz_set_u256v(q, qr.quotDw0, qr.quotDw1, qr.quotDw2, qr.quotDw3);
    mpz_mul(q, q, by);
    mpz_add(q, q, r);
    CHECK(mpz_cmp(q, bx) == 0, "round-trip failed for %s", label);
    mpz_clears(bx, by, q, r, NULL);
}

static void test_testCase(void) {
    const struct {
        const char *name;
        int64_t x[4];
        int64_t y[2];
    } cases[] = {
        {"y in 64 bits, small", {(int64_t)0xDEADBEEFCAFEBABEULL, 0x12345678, 0x0, 0x0}, {(int64_t)0xf4243ULL, (int64_t)0x0ULL}},
        {"y=1 (identity)", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL}, {(int64_t)0x1ULL, (int64_t)0x0ULL}},
        {"y=UInt64.max, x=max256", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL}, {(int64_t)0xffffffffffffffffULL, (int64_t)0x0ULL}},
        {"x<y, both 128-bit", {0x23456789ABCDEF01, 0x1, 0x0, 0x0}, {(int64_t)0x0ULL, (int64_t)0x2ULL}},
        {"x=y, both 128-bit", {0x123456789ABCDEF0, (int64_t)0xDEADBEEFCAFEBABEULL, 0x0, 0x0}, {(int64_t)0x123456789abcdef0ULL, (int64_t)0xdeadbeefcafebabeULL}},
        {"x>y, both 128-bit, exact", {0x0, 0x5, 0x0, 0x0}, {(int64_t)0x0ULL, (int64_t)0x1ULL}},
        {"x>y, both 128-bit, with remainder", {0x7, 0x100, 0x0, 0x0}, {(int64_t)0x0ULL, (int64_t)0x1ULL}},
        {"x=2^128-1, y=2^65", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, 0x0, 0x0}, {(int64_t)0x0ULL, (int64_t)0x2ULL}},
        {"x=2^128-1, y=2^128-1", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, 0x0, 0x0}, {(int64_t)0xffffffffffffffffULL, (int64_t)0xffffffffffffffffULL}},
        {"knuth y=2^65, x=2^200", {0x0, 0x0, 0x100, 0x0}, {(int64_t)0x0ULL, (int64_t)0x2ULL}},
        {"knuth y=2^65+1, x=max256", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL}, {(int64_t)0x1ULL, (int64_t)0x2ULL}},
        {"knuth y=2^96-1, x=max256", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL}, {(int64_t)0xffffffffffffffffULL, (int64_t)0xffffffffULL}},
        {"knuth y=2^96, x=max256 (boundary n=3 vs n=4)", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL}, {(int64_t)0x0ULL, (int64_t)0x100000000ULL}},
        {"knuth y=2^96+1, x=max256 (just over n=4 boundary)", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL}, {(int64_t)0x1ULL, (int64_t)0x100000000ULL}},
        {"knuth y=2^127 (top bit only), x=max256", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL}, {(int64_t)0x0ULL, (int64_t)0x8000000000000000ULL}},
        {"knuth y=UInt128.max, x=max256", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL}, {(int64_t)0xffffffffffffffffULL, (int64_t)0xffffffffffffffffULL}},
        {"knuth y=UInt128.max-1, x=max256", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL}, {(int64_t)0xfffffffffffffffeULL, (int64_t)0xffffffffffffffffULL}},
        {"knuth messy n=3", {0xFEDCBA987654321, (int64_t)0xFEDCBA9876543210ULL, 0x123456789ABCDEF0, (int64_t)0xDEADBEEFCAFEBABEULL}, {(int64_t)0x9e3779b97f4a7c15ULL, (int64_t)0x100000001ULL}},
        {"knuth messy n=4", {0x6666777788889999, 0x2222333344445555, (int64_t)0xEEEEFFFF00001111ULL, (int64_t)0xAAAABBBBCCCCDDDDULL}, {(int64_t)0x9e3779b97f4a7c15ULL, (int64_t)0xdeadbeefcafebabeULL}},
        {"knuth y=2^96+3, x=y*7", {0x15, 0x0, 0x7, 0x0}, {(int64_t)0x3ULL, (int64_t)0x100000000ULL}},
        {"knuth y=10^20, x=y*10", {0x35C9ADC5DEA00000, 0x36, 0x0, 0x0}, {(int64_t)0x6bc75e2d63100000ULL, (int64_t)0x5ULL}},
        {"knuth y=10^25, x=y*7 (exact)", {(int64_t)0x9A8C08FA06000000ULL, 0x39E713, 0x0, 0x0}, {(int64_t)0x161401484a000000ULL, (int64_t)0x84595ULL}},
        {"knuth bitLenDelta=1, n=3", {(int64_t)0xFFFFFFFFFFFFFFFFULL, (int64_t)0xFFFFFFFFFFFFFFFFULL, 0x1, 0x0}, {(int64_t)0x8000000000000000ULL, (int64_t)0x100000000ULL}},
        {"knuth bitLenDelta=1, n=4", {0x0, 0x0, 0x0, (int64_t)0xFFFFFFFFFFFFFFFFULL}, {(int64_t)0x0ULL, (int64_t)0x8000000000000000ULL}},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        U256 x = {cases[i].x[0], cases[i].x[1], cases[i].x[2], cases[i].x[3]};
        divCheck(x, (U128){cases[i].y[0], cases[i].y[1]}, cases[i].name);
    }
}

static void test_divRem128_randomized(void) {
    SplitMix64 rng = {0x02560128D1F0ULL};
    for (int i = 0; i < 2000; i++) {
        U256 x = {(int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng),
                  (int64_t)splitmix_next(&rng)};
        // Random y in (1, 2^128 - 1]; force at least one bit set.
        U128 y = {(int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng)};
        if (y.dw1 == 0 && (uint64_t)y.dw0 < 2) { y.dw0 = 2; }
        divCheck(x, y, "random");
    }
}

int main(void) {
    test_testCase();
    test_divRem128_randomized();
    if (failures != 0) {
        fprintf(stderr, "test_u256_div: %d failures\n", failures);
        return 1;
    }
    printf("test_u256_div: OK\n");
    return 0;
}

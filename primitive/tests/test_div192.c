// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include <stdint.h>
#include <stdio.h>

#include <gmp.h>

#include "MulPow10.h"
#include "PrimitiveTables.h"
#include "Residue.h"
#include "U128DivRem.h"
#include "U256Div.h"

// divRem_q128r64_192x64 (PrimitiveLayer.md D54) against a GMP oracle, and the
// one-word-divisor branch of u256DivRem_128 / u256DivResidue_128 against the
// old full-quotient path (u256DivRem128 + 128-bit residue) that sqrt keeps.
static int failures = 0;
#define CHECK(cond, ...)                                          \
    do {                                                          \
        if (!(cond)) {                                            \
            failures++;                                           \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);  \
            fprintf(stderr, __VA_ARGS__);                         \
            fprintf(stderr, "\n");                                \
        }                                                         \
    } while (0)

static uint64_t rng = 0x0D54D54D54D54D54ULL;
static uint64_t nextRand(void) {
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return rng;
}

static void mpz_set_u64(mpz_t z, uint64_t v) {
    mpz_set_ui(z, (unsigned long)(v >> 32));
    mpz_mul_2exp(z, z, 32);
    mpz_add_ui(z, z, (unsigned long)(v & 0xFFFFFFFFu));
}

static void mpz_set_limbs(mpz_t z, uint64_t x0, uint64_t x1, uint64_t x2) {
    mpz_t t;
    mpz_init(t);
    mpz_set_u64(z, x2);
    mpz_mul_2exp(z, z, 64);
    mpz_set_u64(t, x1);
    mpz_add(z, z, t);
    mpz_mul_2exp(z, z, 64);
    mpz_set_u64(t, x0);
    mpz_add(z, z, t);
    mpz_clear(t);
}

// Round-trip oracle: q*y + r == x and 0 <= r < y uniquely determine (q, r).
static void checkPrimitive(uint64_t x0, uint64_t x1, uint64_t x2, uint64_t y) {
    Quot128Rem64 qr = divRem_q128r64_192x64((int64_t)x0, (int64_t)x1, (int64_t)x2, (int64_t)y);
    mpz_t mx, mq, my, mr, back;
    mpz_inits(mx, mq, my, mr, back, NULL);
    mpz_set_limbs(mx, x0, x1, x2);
    mpz_set_limbs(mq, (uint64_t)qr.quotDw0, (uint64_t)qr.quotDw1, 0);
    mpz_set_u64(my, y);
    mpz_set_u64(mr, (uint64_t)qr.remDw0);
    mpz_mul(back, mq, my);
    mpz_add(back, back, mr);
    CHECK(mpz_cmp(back, mx) == 0 && mpz_cmp(mr, my) < 0,
          "divRem_q128r64_192x64(%016llx:%016llx:%016llx / %016llx) round-trip fails",
          (unsigned long long)x2, (unsigned long long)x1, (unsigned long long)x0,
          (unsigned long long)y);
    mpz_clears(mx, mq, my, mr, back, NULL);
}

// New one-word branch vs the old full-quotient path: identical q, r, residue.
static void checkDifferential(uint64_t x0, uint64_t x1, uint64_t x2, uint64_t y) {
    U256 x = {.dw0 = (int64_t)x0, .dw1 = (int64_t)x1, .dw2 = (int64_t)x2, .dw3 = 0};
    U128 d = {.dw0 = (int64_t)y, .dw1 = 0};
    Quot256Rem128 old = u256DivRem128(x, d);
    Residue oldRes = residueFromRemainderDivisor_128(old.remDw0, old.remDw1, d.dw0, d.dw1);
    Quot128Rem128 got = u256DivRem_128(x, d);
    CHECK(got.quotDw0 == old.quotDw0 && got.quotDw1 == old.quotDw1 && old.quotDw2 == 0 &&
              old.quotDw3 == 0 && got.remDw0 == old.remDw0 && got.remDw1 == old.remDw1,
          "u256DivRem_128 differs from old path (y=%016llx)", (unsigned long long)y);
    Quot128Residue gr = u256DivResidue_128(x, d);
    CHECK(gr.quotDw0 == old.quotDw0 && gr.quotDw1 == old.quotDw1 && gr.residue == oldRes,
          "u256DivResidue_128 differs from old path (y=%016llx)", (unsigned long long)y);
}

// Random (x2, y) with x2 <u y, the primitive's precondition.
static void randCase(uint64_t *x0, uint64_t *x1, uint64_t *x2, uint64_t *y) {
    int bits = 1 + (int)(nextRand() % 64);
    uint64_t uy = nextRand() >> (64 - bits);
    if (uy < 2) { uy = 2; }
    *x0 = nextRand();
    *x1 = nextRand();
    *x2 = nextRand() % uy;
    *y = uy;
}

// Decimal digit count of the 128-bit value (c1:c0); 0 for zero.
static int digitLen(uint64_t c0, uint64_t c1) {
    int n = 0;
    while (c0 != 0 || c1 != 0) {
        Quot128Rem64 qr = divRem_q128r64_128x64((int64_t)c0, (int64_t)c1, 10);
        c0 = (uint64_t)qr.quotDw0;
        c1 = (uint64_t)qr.quotDw1;
        n++;
    }
    return n;
}

static void test_div192(void) {
    const uint64_t M = ~(uint64_t)0;
    const uint64_t ys[] = {1, 2, 3, 10, 0xFFFF, 0x10000, 0xFFFFFFFFull, 0x100000000ull,
                           1ull << 62, 1ull << 63, M, 999999999999999999ull,
                           1000000000000000000ull};
    const uint64_t lows[][2] = {{0, 0}, {M, M}, {1, 0}, {M, 0}, {0, M}};
    for (size_t i = 0; i < sizeof ys / sizeof ys[0]; i++) {
        uint64_t y = ys[i];
        const uint64_t x2s[] = {0, 1, y / 2, y - 1};
        for (size_t j = 0; j < 4; j++) {
            if (x2s[j] >= y) { continue; }
            for (size_t k = 0; k < 5; k++) {
                checkPrimitive(lows[k][0], lows[k][1], x2s[j], y);
                checkDifferential(lows[k][0], lows[k][1], x2s[j], y);
            }
        }
    }
    for (int i = 0; i < 500000; i++) {
        uint64_t x0, x1, x2, y;
        randCase(&x0, &x1, &x2, &y);
        checkPrimitive(x0, x1, x2, y);
        checkDifferential(x0, x1, x2, y);
    }
    // The d128 divide's own inputs: a coefficient of dx digits scaled by 10^k
    // over every one-word divisor width dy (1..19 digits), k making the
    // quotient 34-35 digits (the WD scaled path).
    for (int i = 0; i < 200000; i++) {
        int dy = 1 + (int)(nextRand() % 19);
        int dx = 1 + (int)(nextRand() % 34);
        uint64_t lo = (uint64_t)pow10_128_dw0(dy - 1);
        uint64_t y = lo + nextRand() % ((uint64_t)pow10_128_dw0(dy) - lo);
        uint64_t c0 = nextRand(), c1 = nextRand() >> 15;
        while (digitLen(c0, c1) > dx) {
            c0 = (c0 >> 3) | (c1 << 61);
            c1 = c1 >> 3;
        }
        if (c0 == 0 && c1 == 0) { continue; }
        int k = 34 - (digitLen(c0, c1) - dy);
        U256 x = mulPow10_256_128((int64_t)c0, (int64_t)c1, k);
        if (x.dw3 != 0) {
            failures++;
            fprintf(stderr, "FAIL: scaled dividend exceeds 192 bits (dx=%d dy=%d k=%d)\n", dx, dy, k);
            break;
        }
        checkDifferential((uint64_t)x.dw0, (uint64_t)x.dw1, (uint64_t)x.dw2, y);
    }
}

int main(void) {
    test_div192();
    printf("test_div192: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}

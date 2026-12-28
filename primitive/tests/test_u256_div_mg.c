// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Correctness sweep for the Möller–Granlund reciprocal divides that replaced
// Knuth Algorithm D. The oracle is the independent round-trip identity
// q*y + r == x with 0 <= r < y, which uniquely determines (q, r) — so these
// checks need no reference divider. Covers all three production entry points:
//   - div_256_128_q128r128_mg   (≤128-bit-quotient divide hot path, Alg. 5 ×2)
//   - div_256_128_q256r128_mg   (full-quotient sqrt/D38 path, Alg. 5 loop)
//   - divRem_q256r64_256x64     (33–64-bit divisor arm, Alg. 4 ×4)

#include "test_util.h"
#include "U256DivMG.h"
#include "U256DivRem64.h"

static int failures = 0;

// q*y + r == x and r < y, with q and r given as mpz.
static void roundTrip(U256 x, mpz_t y, mpz_t q, mpz_t r, const char *label) {
    mpz_t bx, back;
    mpz_inits(bx, back, NULL);
    mpz_set_u256v(bx, x.dw0, x.dw1, x.dw2, x.dw3);
    CHECK(mpz_cmp(r, y) < 0, "remainder >= divisor (%s)", label);
    mpz_mul(back, q, y);
    mpz_add(back, back, r);
    CHECK(mpz_cmp(back, bx) == 0, "round-trip q*y+r != x (%s)", label);
    mpz_clears(bx, back, NULL);
}

static U128 randomDivisor(SplitMix64 *rng) {
    // Random, forced > 2^64, varied top-limb bit-length.
    int shift = splitmix_range(rng, 0, 63);
    uint64_t n = splitmix_next(rng);
    if (n == 0) { n = 1; }
    uint64_t yHi = (n >> shift) | 1;
    return (U128){(int64_t)splitmix_next(rng), (int64_t)yHi};
}

// MARK: - 2-step divide hot path (q ≤ 128 bits)

static void test_divHotPath_classN_randomized(void) {
    // class-N: scaledNumerator = cx * 10^34, divisor = cy, cx, cy ∈ [10^33, 10^34)
    // → ~34-digit quotient (< 2^128) and cy > 2^96 (the common D128 divide shape).
    SplitMix64 rng = {0x0D1F0001ULL};
    mpz_t lo33, p34, span, cx, cy, t, q, r;
    mpz_inits(lo33, p34, span, cx, cy, t, q, r, NULL);
    mpz_ten(lo33, 33);
    mpz_ten(p34, 34);
    mpz_sub(span, p34, lo33);
    for (int i = 0; i < 50000; i++) {
        mpz_set_u128v(t, (int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng));
        mpz_mod(cx, t, span);
        mpz_add(cx, cx, lo33);
        mpz_set_u128v(t, (int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng));
        mpz_mod(cy, t, span);
        mpz_add(cy, cy, lo33);
        mpz_mul(t, cx, p34);
        int64_t xl[4], yl[2];
        mpz_get_limbs(t, xl, 4);
        mpz_get_limbs(cy, yl, 2);
        U256 x = {xl[0], xl[1], xl[2], xl[3]};
        Quot128Rem128 g = div_256_128_q128r128_mg(x, (U128){yl[0], yl[1]});
        mpz_set_u128v(q, g.quotDw0, g.quotDw1);
        mpz_set_u128v(r, g.remDw0, g.remDw1);
        roundTrip(x, cy, q, r, "classN");
    }
    mpz_clears(lo33, p34, span, cx, cy, t, q, r, NULL);
}

static void test_divHotPath_broadSweep(void) {
    SplitMix64 rng = {0x0D1F0002ULL};
    int checked = 0;
    mpz_t by, xHi, q, r;
    mpz_inits(by, xHi, q, r, NULL);
    for (int i = 0; i < 200000; i++) {
        U128 y = randomDivisor(&rng);
        // Dividend: random 256-bit, varied size.
        int xShift = splitmix_range(&rng, 0, 127);
        int64_t lo0 = (int64_t)splitmix_next(&rng), lo1 = (int64_t)splitmix_next(&rng);
        mpz_set_u128v(xHi, (int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng));
        mpz_fdiv_q_2exp(xHi, xHi, (unsigned long)xShift);
        mpz_set_u128v(by, y.dw0, y.dw1);
        // In-contract for the 2-step wrapper: x > 2^128 and quotient ≤ 128 bits (xHi < y).
        if (mpz_sgn(xHi) == 0 || mpz_cmp(xHi, by) >= 0) { continue; }
        int64_t hl[2];
        mpz_get_limbs(xHi, hl, 2);
        U256 x = {lo0, lo1, hl[0], hl[1]};
        Quot128Rem128 g = div_256_128_q128r128_mg(x, y);
        mpz_set_u128v(q, g.quotDw0, g.quotDw1);
        mpz_set_u128v(r, g.remDw0, g.remDw1);
        roundTrip(x, by, q, r, "broad2step");
        checked++;
    }
    CHECK(checked > 50000, "too few in-contract cases (%d)", checked);
    mpz_clears(by, xHi, q, r, NULL);
}

// MARK: - Full-quotient path (q up to ~192 bits; sqrt / D38)

static void test_divFullQuotient_broadSweep(void) {
    SplitMix64 rng = {0x0D1F0003ULL};
    int checked = 0;
    mpz_t by, q, r;
    mpz_inits(by, q, r, NULL);
    for (int i = 0; i < 200000; i++) {
        U128 y = randomDivisor(&rng);
        U256 x = {(int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng),
                  (int64_t)splitmix_next(&rng)};
        // General path contract: x > 2^128 and y > 2^64. Quotient may exceed 128 bits.
        if (x.dw2 == 0 && x.dw3 == 0) { continue; }
        Quot256Rem128 g = div_256_128_q256r128_mg(x, y);
        mpz_set_u128v(by, y.dw0, y.dw1);
        mpz_set_u256v(q, g.quotDw0, g.quotDw1, g.quotDw2, g.quotDw3);
        mpz_set_u128v(r, g.remDw0, g.remDw1);
        roundTrip(x, by, q, r, "fullQuot");
        checked++;
    }
    CHECK(checked > 50000, "too few in-contract cases (%d)", checked);
    mpz_clears(by, q, r, NULL);
}

// MARK: - 33–64-bit divisor arm (Alg. 4 ×4, via the canonical dispatcher)

static void test_div256by64_arm_broadSweep(void) {
    SplitMix64 rng = {0x0D1F0004ULL};
    mpz_t by, q, r;
    mpz_inits(by, q, r, NULL);
    for (int i = 0; i < 200000; i++) {
        // 33–64-bit divisor, not a power of two (so it reaches the M&G arm).
        uint64_t d0 = splitmix_next(&rng) | (1ULL << 32);
        if ((d0 & (d0 - 1)) == 0) { d0 |= 3; }
        U256 x = {(int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng),
                  (int64_t)splitmix_next(&rng)};
        Quot256Rem64 g = divRem_q256r64_256x64(x.dw0, x.dw1, x.dw2, x.dw3, (int64_t)d0);
        mpz_set_u64v(by, (int64_t)d0);
        mpz_set_u256v(q, g.quotDw0, g.quotDw1, g.quotDw2, g.quotDw3);
        mpz_set_u64v(r, g.remDw0);
        roundTrip(x, by, q, r, "arm256by64");
    }
    mpz_clears(by, q, r, NULL);
}

int main(void) {
    test_divHotPath_classN_randomized();
    test_divHotPath_broadSweep();
    test_divFullQuotient_broadSweep();
    test_div256by64_arm_broadSweep();
    if (failures != 0) {
        fprintf(stderr, "test_u256_div_mg: %d failures\n", failures);
        return 1;
    }
    printf("test_u256_div_mg: OK\n");
    return 0;
}

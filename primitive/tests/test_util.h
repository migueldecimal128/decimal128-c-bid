// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_TEST_UTIL_H
#define DECIMAL128C_TEST_UTIL_H

#include <stdint.h>
#include <stdio.h>

#include <stdbool.h>

#include <gmp.h>

// Minimal harness. Each test .c defines `static int failures = 0;`; CHECK
// increments it and reports. main returns `failures != 0` (CTest keys on it).
#ifndef CHECK
#define CHECK(cond, ...)                                          \
    do {                                                          \
        if (!(cond)) {                                            \
            failures++;                                           \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);  \
            fprintf(stderr, __VA_ARGS__);                         \
            fprintf(stderr, "\n");                                \
        }                                                         \
    } while (0)
#endif

// Set an mpz to the unsigned value of a single limb (LP64: unsigned long = 64).
static inline void mpz_set_u64v(mpz_t z, int64_t v) {
    mpz_set_ui(z, (unsigned long)(uint64_t)v);
}

// Set an mpz to the unsigned 128-bit value of two ascending limbs.
static inline void mpz_set_u128v(mpz_t z, int64_t dw0, int64_t dw1) {
    mpz_t lo;
    mpz_init(lo);
    mpz_set_ui(z, (unsigned long)(uint64_t)dw1);
    mpz_mul_2exp(z, z, 64);
    mpz_set_ui(lo, (unsigned long)(uint64_t)dw0);
    mpz_add(z, z, lo);
    mpz_clear(lo);
}

// Set an mpz to the unsigned 256-bit value of four ascending limbs.
static inline void mpz_set_u256v(mpz_t z, int64_t dw0, int64_t dw1, int64_t dw2, int64_t dw3) {
    mpz_t t;
    mpz_init(t);
    mpz_set_ui(z, (unsigned long)(uint64_t)dw3);
    mpz_mul_2exp(z, z, 64);
    mpz_set_ui(t, (unsigned long)(uint64_t)dw2);
    mpz_add(z, z, t);
    mpz_mul_2exp(z, z, 64);
    mpz_set_ui(t, (unsigned long)(uint64_t)dw1);
    mpz_add(z, z, t);
    mpz_mul_2exp(z, z, 64);
    mpz_set_ui(t, (unsigned long)(uint64_t)dw0);
    mpz_add(z, z, t);
    mpz_clear(t);
}

// Extract the low n ascending 64-bit limbs of a nonnegative mpz into out.
static inline void mpz_get_limbs(mpz_t v, int64_t *out, int n) {
    mpz_t t;
    mpz_init_set(t, v);
    for (int i = 0; i < n; i++) {
        out[i] = (int64_t)(uint64_t)mpz_get_ui(t); // low 64 bits (LP64)
        mpz_fdiv_q_2exp(t, t, 64);
    }
    mpz_clear(t);
}

// Expected Residue for remainder R against modulus mod (mod even):
// 0 EXACT, 1 LT_HALF, 2 HALF, 3 GT_HALF -- the (round<<1)|sticky encoding.
static inline int expected_residue(mpz_t R, mpz_t mod) {
    if (mpz_sgn(R) == 0) {
        return 0;
    }
    mpz_t half;
    mpz_init(half);
    mpz_fdiv_q_2exp(half, mod, 1); // mod / 2
    int c = mpz_cmp(R, half);
    mpz_clear(half);
    return (c < 0) ? 1 : (c == 0) ? 2 : 3;
}

// True iff z equals the unsigned value of the n ascending limbs.
static inline bool mpz_eq_limbs(mpz_t z, const int64_t *limbs, int n) {
    mpz_t v, t;
    mpz_init(v);
    mpz_init(t);
    for (int i = n - 1; i >= 0; i--) {
        mpz_mul_2exp(v, v, 64);
        mpz_set_ui(t, (unsigned long)(uint64_t)limbs[i]);
        mpz_add(v, v, t);
    }
    bool eq = mpz_cmp(z, v) == 0;
    mpz_clear(v);
    mpz_clear(t);
    return eq;
}

static inline bool mpz_eq_u128v(mpz_t z, int64_t dw0, int64_t dw1) {
    int64_t l[2] = {dw0, dw1};
    return mpz_eq_limbs(z, l, 2);
}

static inline bool mpz_eq_u256v(mpz_t z, int64_t dw0, int64_t dw1, int64_t dw2, int64_t dw3) {
    int64_t l[4] = {dw0, dw1, dw2, dw3};
    return mpz_eq_limbs(z, l, 4);
}

// z = 10^k.
static inline void mpz_ten(mpz_t z, int k) { mpz_ui_pow_ui(z, 10, (unsigned long)k); }

// Deterministic test RNG (SplitMix64), so a failure reproduces.
typedef struct {
    uint64_t state;
} SplitMix64;

static inline uint64_t splitmix_next(SplitMix64 *r) {
    r->state += 0x9E3779B97F4A7C15ULL;
    uint64_t z = r->state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

// Uniform in lo..=hi (modulo bias is irrelevant for tests).
static inline int splitmix_range(SplitMix64 *r, int lo, int hi) {
    return lo + (int)(splitmix_next(r) % (uint64_t)(hi - lo + 1));
}

// out = a value in [0, n), n > 0.
static inline void splitmix_below(SplitMix64 *r, mpz_t out, mpz_t n) {
    mpz_set_ui(out, 0);
    size_t words = mpz_sizeinbase(n, 2) / 64 + 2;
    mpz_t t;
    mpz_init(t);
    for (size_t i = 0; i < words; i++) {
        mpz_mul_2exp(out, out, 64);
        mpz_set_ui(t, (unsigned long)splitmix_next(r));
        mpz_add(out, out, t);
    }
    mpz_mod(out, out, n);
    mpz_clear(t);
}

#endif

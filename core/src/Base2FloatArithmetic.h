// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Base2Float: radix-2 floating point whose significand is bn 64-bit words, bn = 4, 6 or 12 (256,
// 384 or 768 bits). A value is (-1)^neg * 0.w * 2^e, with the top bit of w[bn - 1] set, or zero,
// with w all 0; e is an int with no fixed range, and there are no subnormals, infinities or NaNs.
// Not an IEEE 754 format. The operations: add, multiply, divide, square root and times a power of
// ten, each right to a few last bits. Every function takes the word count bn; a number holds
// BASE2_FLOAT_WORD_COUNT words whatever its bn, and only the low bn are in use. Base2FloatKernel.c
// calls with bn = 6, then 12; FixedPointTrig.c and FixedPointHyperbolic.c with bn = 4. Ported from
// decimal128-c-libbid 648b420 (src/bid_wide_impl.h).
#ifndef BASE2_FLOAT_ARITHMETIC_H
#define BASE2_FLOAT_ARITHMETIC_H

#include <math.h> // frexp, ldexp, sqrt
#include <stdbool.h>
#include <stdint.h>

#include "FixedPointExpLog.h" // u128, the u64 array functions
// the words of the widest number
#define BASE2_FLOAT_WORD_COUNT 12

typedef struct {
    uint64_t w[BASE2_FLOAT_WORD_COUNT];
    int e;
    bool neg;
} Base2Float;

static inline bool isZero_base2Float(int bn, const Base2Float *a) { return a->w[bn - 1] == 0; }

static inline Base2Float norm_base2Float(int bn, const uint64_t *w, int n, int e, bool neg) { // n words, at least bn + 1
    Base2Float r = {{0}, 0, false};
    int top = n - 1;
    while ((top >= 0) && (w[top] == 0)) { top--; }
    if (top < 0) { return r; }
    int sh = 64 - bitLen_u64(w[top]);
    for (int i = 0; i < bn; i++) {
        uint64_t hi = (top - i >= 0) ? w[top - i] : 0, lo = (top - i - 1 >= 0) ? w[top - i - 1] : 0;
        r.w[bn - 1 - i] = (sh == 0) ? hi : ((hi << sh) | (lo >> (64 - sh)));
    }
    r.e = e - 64 * (n - 1 - top) - sh;
    r.neg = neg;
    return r;
}

static inline Base2Float of_base2Float(int bn, int64_t v) {
    uint64_t w[BASE2_FLOAT_WORD_COUNT + 1] = {0};
    w[bn] = (v < 0) ? (uint64_t)0 - (uint64_t)v : (uint64_t)v;
    return norm_base2Float(bn, w, bn + 1, 64, v < 0);
}

static inline Base2Float of128_base2Float(int bn, u128 c) {
    uint64_t w[BASE2_FLOAT_WORD_COUNT + 1] = {0};
    w[bn] = u128_hi(c);
    w[bn - 1] = u128_lo(c);
    return norm_base2Float(bn, w, bn + 1, 128, false);
}

static inline Base2Float load_base2Float(int bn, const uint64_t *c, int e) { // of BASE2_FLOAT_WORD_COUNT words
    Base2Float r = {{0}, e, false};
    for (int i = 0; i < bn; i++) { r.w[i] = c[BASE2_FLOAT_WORD_COUNT - bn + i]; }
    return r;
}

static inline Base2Float mul_base2Float(int bn, Base2Float a, Base2Float b) {
    uint64_t p[2 * BASE2_FLOAT_WORD_COUNT];
    mul_u64Array(p, a.w, bn, b.w, bn);
    return norm_base2Float(bn, p, 2 * bn, a.e + b.e, a.neg != b.neg);
}

// a^2, the same as mul_base2Float(bn, a, a): the exact square, normalized.
static inline Base2Float sqr_base2Float(int bn, Base2Float a) {
    uint64_t p[2 * BASE2_FLOAT_WORD_COUNT];
    sqr_u64Array(p, a.w, bn);
    return norm_base2Float(bn, p, 2 * bn, 2 * a.e, false);
}

static inline Base2Float mulw_base2Float(int bn, Base2Float a, uint64_t m) {
    uint64_t p[BASE2_FLOAT_WORD_COUNT + 1];
    mul_u64Array(p, &m, 1, a.w, bn);
    return norm_base2Float(bn, p, bn + 1, a.e + 64, a.neg);
}

static inline Base2Float divw_base2Float(int bn, Base2Float a, uint64_t d) {
    uint64_t q[BASE2_FLOAT_WORD_COUNT + 2], r = 0;
    for (int i = bn + 1; i >= 0; i--) { q[i] = udiv128(&r, r, (i >= 2) ? a.w[i - 2] : 0, d); }
    return norm_base2Float(bn, q, bn + 2, a.e, a.neg);
}

// a / 10^k, k from 0 to 19: divw_base2Float by 10^k with reciprocal multiplies, no divide
static inline Base2Float divPow10w_base2Float(int bn, Base2Float a, int k) {
    uint64_t q[BASE2_FLOAT_WORD_COUNT + 2], r = 0;
    for (int i = bn + 1; i >= 0; i--) { q[i] = udiv128_pow10(&r, r, (i >= 2) ? a.w[i - 2] : 0, k); }
    return norm_base2Float(bn, q, bn + 2, a.e, a.neg);
}

static inline Base2Float negate_base2Float(Base2Float a) {
    a.neg = !a.neg;
    return a;
}

static inline Base2Float scale_base2Float(Base2Float a, int n) {
    a.e += n;
    return a;
}

static inline Base2Float add_base2Float(int bn, Base2Float a, Base2Float b) {
    if (isZero_base2Float(bn, &a)) { return b; }
    if (isZero_base2Float(bn, &b)) { return a; }
    if (a.e < b.e) {
        Base2Float t = a;
        a = b;
        b = t;
    }
    if (a.e - b.e > 64 * (bn + 1)) { return a; }
    uint64_t x[BASE2_FLOAT_WORD_COUNT + 2] = {0}, y[BASE2_FLOAT_WORD_COUNT + 2] = {0}, z[BASE2_FLOAT_WORD_COUNT + 2], c = 0;
    for (int i = 0; i < bn; i++) {
        x[i + 1] = a.w[i];
        y[i + 1] = b.w[i];
    }
    shr_u64Array(z, bn + 2, y, bn + 2, a.e - b.e);
    if (a.neg == b.neg) {
        for (int i = 0; i < bn + 2; i++) { c = addCarry64(&x[i], c, x[i], z[i]); }
        return norm_base2Float(bn, x, bn + 2, a.e + 64, a.neg);
    }
    for (int i = 0; i < bn + 2; i++) { c = subBorrow64(&x[i], c, x[i], z[i]); }
    if (c != 0) { neg_u64Array(x, bn + 2); }
    return norm_base2Float(bn, x, bn + 2, a.e + 64, a.neg != (c != 0));
}

static inline Base2Float sub_base2Float(int bn, Base2Float a, Base2Float b) { return add_base2Float(bn, a, negate_base2Float(b)); }

static inline double toDouble_base2Float(int bn, Base2Float a) { // for |exponent| below 1000
    double d = ldexp((double)a.w[bn - 1] + (double)a.w[bn - 2] * 0x1p-64, a.e - 64);
    return a.neg ? -d : d;
}

static inline Base2Float ofDouble_base2Float(int bn, double d) {
    int e;
    double m = frexp(d, &e);
    return scale_base2Float(of_base2Float(bn, (int64_t)ldexp(m, 53)), e - 53);
}

static inline Base2Float inv_base2Float(int bn, Base2Float a) {
    int e = a.e;
    a.e = 0;
    Base2Float r = ofDouble_base2Float(bn, 1 / toDouble_base2Float(bn, a));
    for (int bits = 50; bits < 64 * bn; bits *= 2) { r = add_base2Float(bn, r, mul_base2Float(bn, r, sub_base2Float(bn, of_base2Float(bn, 1), mul_base2Float(bn, a, r)))); }
    return scale_base2Float(r, -e);
}

static inline Base2Float div_base2Float(int bn, Base2Float a, Base2Float b) { return mul_base2Float(bn, a, inv_base2Float(bn, b)); }

// a * 10^j
static inline Base2Float pow10_base2Float(int bn, Base2Float a, int j) {
    int n = (j < 0) ? -j : j;
    if (n <= 76) {
        for (; n > 0; n -= 19) {
            int t = (n < 19) ? n : 19;
            a = (j < 0) ? divPow10w_base2Float(bn, a, t) : mulw_base2Float(bn, a, p10lo(t));
        }
        return a;
    }
    Base2Float r = of_base2Float(bn, 1), p = of_base2Float(bn, 10);
    for (; n > 0; n >>= 1) {
        if ((n & 1) != 0) { r = mul_base2Float(bn, r, p); }
        p = sqr_base2Float(bn, p);
    }
    return (j < 0) ? div_base2Float(bn, a, r) : mul_base2Float(bn, a, r);
}

static inline Base2Float sqrt_base2Float(int bn, Base2Float a) { // a >= 0
    if (isZero_base2Float(bn, &a)) { return a; }
    int half = a.e >> 1;
    a.e &= 1;
    Base2Float r = ofDouble_base2Float(bn, 1 / sqrt(toDouble_base2Float(bn, a)));
    for (int bits = 50; bits < 64 * bn; bits *= 2) {
        Base2Float t = sub_base2Float(bn, of_base2Float(bn, 1), mul_base2Float(bn, a, sqr_base2Float(bn, r)));
        r = add_base2Float(bn, r, scale_base2Float(mul_base2Float(bn, r, t), -1));
    }
    return scale_base2Float(mul_base2Float(bn, a, r), half);
}

#endif

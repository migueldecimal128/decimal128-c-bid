// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Binary floating point of BN 64-bit words: add, multiply, divide, square root and times a power
// of ten, each right to a few last bits. Included once for each BN by WidePrecisionKernel.c (6
// and 12) and FixedPointHyperbolic.c (4), which #define BN first; W(name) is name_wBN, and wf is
// the number type. Ported from decimal128-c-libbid 648b420 (src/bid_wide_impl.h).
// A number is (-1)^neg * 0.w * 2^e, with the top bit of w set, or zero, with w all 0.

#define WIDE_CAT2(a, b) a##_w##b
#define WIDE_CAT(a, b) WIDE_CAT2(a, b)
#define W(name) WIDE_CAT(name, BN)
#define wf W(wf)

typedef struct {
    uint64_t w[BN];
    int e;
    bool neg;
} wf;

static inline bool W(isZero)(const wf *a) { return a->w[BN - 1] == 0; }

static inline wf W(norm)(const uint64_t *w, int n, int e, bool neg) { // n words, at least BN + 1
    wf r = {{0}, 0, false};
    int top = n - 1;
    while ((top >= 0) && (w[top] == 0)) { top--; }
    if (top < 0) { return r; }
    int sh = 64 - bitLen_u64(w[top]);
    for (int i = 0; i < BN; i++) {
        uint64_t hi = (top - i >= 0) ? w[top - i] : 0, lo = (top - i - 1 >= 0) ? w[top - i - 1] : 0;
        r.w[BN - 1 - i] = (sh == 0) ? hi : ((hi << sh) | (lo >> (64 - sh)));
    }
    r.e = e - 64 * (n - 1 - top) - sh;
    r.neg = neg;
    return r;
}

static inline wf W(of)(int64_t v) {
    uint64_t w[BN + 1] = {0};
    w[BN] = (v < 0) ? (uint64_t)0 - (uint64_t)v : (uint64_t)v;
    return W(norm)(w, BN + 1, 64, v < 0);
}

static inline wf W(of128)(u128 c) {
    uint64_t w[BN + 1] = {0};
    w[BN] = u128_hi(c);
    w[BN - 1] = u128_lo(c);
    return W(norm)(w, BN + 1, 128, false);
}

static inline wf W(load)(const uint64_t *c, int e) { // of 12 words
    wf r = {{0}, e, false};
    for (int i = 0; i < BN; i++) { r.w[i] = c[12 - BN + i]; }
    return r;
}

static inline wf W(mul)(wf a, wf b) {
    uint64_t p[2 * BN];
    words_mul(p, a.w, BN, b.w, BN);
    return W(norm)(p, 2 * BN, a.e + b.e, a.neg != b.neg);
}

// a^2, the same as W(mul)(a, a): the exact square, normalized.
static inline wf W(sqr)(wf a) {
    uint64_t p[2 * BN];
    words_sqr(p, a.w, BN);
    return W(norm)(p, 2 * BN, 2 * a.e, false);
}

static inline wf W(mulw)(wf a, uint64_t m) {
    uint64_t p[BN + 1];
    words_mul(p, &m, 1, a.w, BN);
    return W(norm)(p, BN + 1, a.e + 64, a.neg);
}

static inline wf W(divw)(wf a, uint64_t d) {
    uint64_t q[BN + 2], r = 0;
    for (int i = BN + 1; i >= 0; i--) { q[i] = udiv128(r, (i >= 2) ? a.w[i - 2] : 0, d, &r); }
    return W(norm)(q, BN + 2, a.e, a.neg);
}

// a / 10^k, k from 0 to 19: W(divw) by 10^k with reciprocal multiplies, no divide
static inline wf W(divPow10w)(wf a, int k) {
    uint64_t q[BN + 2], r = 0;
    for (int i = BN + 1; i >= 0; i--) { q[i] = udiv128_pow10(r, (i >= 2) ? a.w[i - 2] : 0, k, &r); }
    return W(norm)(q, BN + 2, a.e, a.neg);
}

static inline wf W(negate)(wf a) {
    a.neg = !a.neg;
    return a;
}

static inline wf W(scale)(wf a, int n) {
    a.e += n;
    return a;
}

static inline wf W(add)(wf a, wf b) {
    if (W(isZero)(&a)) { return b; }
    if (W(isZero)(&b)) { return a; }
    if (a.e < b.e) {
        wf t = a;
        a = b;
        b = t;
    }
    if (a.e - b.e > 64 * (BN + 1)) { return a; }
    uint64_t x[BN + 2] = {0}, y[BN + 2] = {0}, z[BN + 2], c = 0;
    for (int i = 0; i < BN; i++) {
        x[i + 1] = a.w[i];
        y[i + 1] = b.w[i];
    }
    words_shr(z, BN + 2, y, BN + 2, a.e - b.e);
    if (a.neg == b.neg) {
        for (int i = 0; i < BN + 2; i++) { c = addCarry64(c, x[i], z[i], &x[i]); }
        return W(norm)(x, BN + 2, a.e + 64, a.neg);
    }
    for (int i = 0; i < BN + 2; i++) { c = subBorrow64(c, x[i], z[i], &x[i]); }
    if (c != 0) { words_negate(x, BN + 2); }
    return W(norm)(x, BN + 2, a.e + 64, a.neg != (c != 0));
}

static inline wf W(sub)(wf a, wf b) { return W(add)(a, W(negate)(b)); }

static inline double W(toDouble)(wf a) { // for |exponent| below 1000
    double d = ldexp((double)a.w[BN - 1] + (double)a.w[BN - 2] * 0x1p-64, a.e - 64);
    return a.neg ? -d : d;
}

static inline wf W(ofDouble)(double d) {
    int e;
    double m = frexp(d, &e);
    return W(scale)(W(of)((int64_t)ldexp(m, 53)), e - 53);
}

static inline wf W(inv)(wf a) {
    int e = a.e;
    a.e = 0;
    wf r = W(ofDouble)(1 / W(toDouble)(a));
    for (int bits = 50; bits < 64 * BN; bits *= 2) { r = W(add)(r, W(mul)(r, W(sub)(W(of)(1), W(mul)(a, r)))); }
    return W(scale)(r, -e);
}

static inline wf W(div)(wf a, wf b) { return W(mul)(a, W(inv)(b)); }

// a * 10^j
static inline wf W(pow10)(wf a, int j) {
    int n = (j < 0) ? -j : j;
    if (n <= 76) {
        for (; n > 0; n -= 19) {
            int t = (n < 19) ? n : 19;
            a = (j < 0) ? W(divPow10w)(a, t) : W(mulw)(a, p10lo(t));
        }
        return a;
    }
    wf r = W(of)(1), p = W(of)(10);
    for (; n > 0; n >>= 1) {
        if ((n & 1) != 0) { r = W(mul)(r, p); }
        p = W(sqr)(p);
    }
    return (j < 0) ? W(div)(a, r) : W(mul)(a, r);
}

static inline wf W(sqrt)(wf a) { // a >= 0
    if (W(isZero)(&a)) { return a; }
    int half = a.e >> 1;
    a.e &= 1;
    wf r = W(ofDouble)(1 / sqrt(W(toDouble)(a)));
    for (int bits = 50; bits < 64 * BN; bits *= 2) {
        wf t = W(sub)(W(of)(1), W(mul)(a, W(sqr)(r)));
        r = W(add)(r, W(scale)(W(mul)(r, t), -1));
    }
    return W(scale)(W(mul)(a, r), half);
}

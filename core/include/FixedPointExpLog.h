// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef FIXED_POINT_EXP_LOG_H
#define FIXED_POINT_EXP_LOG_H

// Fixed-point exp and ln, for pow (D128PowFixedPoint.c) and the elementary functions
// (FixedPointElementary.c). Words are least significant first. Products keep the high
// words and drop the rest, so each is low by less than one last bit. Copied from
// decimal128-c-libbid 7180e91 (src/bid_fixed.h and src/bid_explog.h); only expFixed
// differs: it returns the digits, the exponent and whether the fraction is above a half,
// which the caller rounds, instead of a BID value. divPow10_q128r64_128 and unitOverTen_fixed128 are
// this library's.

#include <stdbool.h>
#include <stdint.h>

#include "Compiler.h"           // PRIM_ALWAYS_INLINE
#include "FinalizeTte.h"        // p10lo, p10hi, pow10_4, bitLen_u64, digitLen_u128
#include "FixedPointTables.h"
#include "DivPow10WordReciprocal.h" // udiv128_pow10, udiv128by64_pow10
#include "Native128.h"          // DECIMAL128_NATIVE_UINT128, umulFull_64_64x64, addCarry64, subBorrow64

// u128: unsigned 128-bit arithmetic modulo 2^128. With a native __int128 each helper is the
// operator it names; MSVC has none (C4235), and there u128 is a pair of words and the helpers
// go through Native128.h's leaves. -DDECIMAL128C_FORCE_SYNTH128 selects the pair on Clang/GCC.
#if DECIMAL128_NATIVE_UINT128
typedef unsigned __int128 u128;
// A 128-bit fraction: the value is n / 2^128. The same type as u128, which stays the name for
// whole numbers (coefficients, powers of ten).
typedef u128 Fixed128;

PRIM_ALWAYS_INLINE u128 pack_128_64x64(uint64_t hi, uint64_t lo) { return ((u128)hi << 64) | lo; }
PRIM_ALWAYS_INLINE uint64_t u128_lo(u128 a) { return (uint64_t)a; }
PRIM_ALWAYS_INLINE uint64_t u128_hi(u128 a) { return (uint64_t)(a >> 64); }
PRIM_ALWAYS_INLINE u128 u128_mul64(uint64_t a, uint64_t b) { return (u128)a * b; }
PRIM_ALWAYS_INLINE u128 u128_add(u128 a, u128 b) { return a + b; }
PRIM_ALWAYS_INLINE u128 u128_add64(u128 a, uint64_t b) { return a + b; }
PRIM_ALWAYS_INLINE u128 u128_sub(u128 a, u128 b) { return a - b; }
PRIM_ALWAYS_INLINE u128 u128_shl(u128 a, int s) { return a << s; }  // 0 <= s < 128
PRIM_ALWAYS_INLINE u128 u128_shr(u128 a, int s) { return a >> s; }  // 0 <= s < 128
PRIM_ALWAYS_INLINE bool u128_lt(u128 a, u128 b) { return a < b; }
PRIM_ALWAYS_INLINE bool u128_is0(u128 a) { return a == 0; }
PRIM_ALWAYS_INLINE double doubleOfUnsigned128(u128 a) { return (double)a; }
// The high 128 bits of a * b.
PRIM_ALWAYS_INLINE Fixed128 mul_fixed128(Fixed128 a, Fixed128 b) {
    uint64_t a0 = (uint64_t)a, a1 = (uint64_t)(a >> 64), b0 = (uint64_t)b, b1 = (uint64_t)(b >> 64);
    u128 x = (u128)a0 * b1, y = (u128)a1 * b0;
    u128 m = (((u128)a0 * b0) >> 64) + (uint64_t)x + (uint64_t)y;
    return (u128)a1 * b1 + (x >> 64) + (y >> 64) + (m >> 64);
}
#else
#include <math.h> // ldexp

typedef struct { uint64_t lo, hi; } u128;
// A 128-bit fraction: the value is n / 2^128. The same type as u128, which stays the name for
// whole numbers (coefficients, powers of ten).
typedef u128 Fixed128;

PRIM_ALWAYS_INLINE u128 pack_128_64x64(uint64_t hi, uint64_t lo) { return (u128){lo, hi}; }
PRIM_ALWAYS_INLINE uint64_t u128_lo(u128 a) { return a.lo; }
PRIM_ALWAYS_INLINE uint64_t u128_hi(u128 a) { return a.hi; }
PRIM_ALWAYS_INLINE u128 u128_mul64(uint64_t a, uint64_t b) {
    u128 r;
    r.lo = umulFull_64_64x64(a, b, &r.hi);
    return r;
}
PRIM_ALWAYS_INLINE u128 u128_add(u128 a, u128 b) {
    u128 r;
    addCarry64(addCarry64(0, a.lo, b.lo, &r.lo), a.hi, b.hi, &r.hi);
    return r;
}
PRIM_ALWAYS_INLINE u128 u128_add64(u128 a, uint64_t b) { return u128_add(a, pack_128_64x64(0, b)); }
PRIM_ALWAYS_INLINE u128 u128_sub(u128 a, u128 b) {
    u128 r;
    subBorrow64(subBorrow64(0, a.lo, b.lo, &r.lo), a.hi, b.hi, &r.hi);
    return r;
}
PRIM_ALWAYS_INLINE u128 u128_shl(u128 a, int s) { // 0 <= s < 128
    if (s == 0) return a;
    if (s >= 64) return pack_128_64x64(a.lo << (s - 64), 0);
    return pack_128_64x64((a.hi << s) | (a.lo >> (64 - s)), a.lo << s);
}
PRIM_ALWAYS_INLINE u128 u128_shr(u128 a, int s) { // 0 <= s < 128
    if (s == 0) return a;
    if (s >= 64) return pack_128_64x64(0, a.hi >> (s - 64));
    return pack_128_64x64(a.hi >> s, (a.lo >> s) | (a.hi << (64 - s)));
}
PRIM_ALWAYS_INLINE bool u128_lt(u128 a, u128 b) { return (a.hi < b.hi) || ((a.hi == b.hi) && (a.lo < b.lo)); }
PRIM_ALWAYS_INLINE bool u128_is0(u128 a) { return (a.hi | a.lo) == 0; }
// Correctly rounded, as the native conversion is: the top 64 bits from the leading one,
// with the bits below it folded into the lowest bit as a sticky bit, convert in one rounding.
PRIM_ALWAYS_INLINE double doubleOfUnsigned128(u128 a) {
    if (a.hi == 0) return (double)a.lo;
    int n = bitLen_u64(a.hi); // the leading one is bit 63 + n; shift right by n
    uint64_t top = (n == 64) ? a.hi : ((a.hi << (64 - n)) | (a.lo >> n));
    uint64_t lost = (n == 64) ? a.lo : (a.lo << (64 - n));
    return ldexp((double)(top | (lost != 0)), n);
}
// The high 128 bits of a * b.
PRIM_ALWAYS_INLINE Fixed128 mul_fixed128(Fixed128 a, Fixed128 b) {
    u128 x = u128_mul64(a.lo, b.hi), y = u128_mul64(a.hi, b.lo);
    u128 m = u128_add64(u128_add64(pack_128_64x64(0, u128_mul64(a.lo, b.lo).hi), x.lo), y.lo);
    return u128_add64(u128_add64(u128_add64(u128_mul64(a.hi, b.hi), x.hi), y.hi), m.hi);
}
#endif

typedef struct { uint64_t w[3]; } Fixed192; // 192 fraction bits unless said otherwise

// 10^k for k from 0 to 38
PRIM_ALWAYS_INLINE u128 powerOfTen128(int k) { return pack_128_64x64(p10hi(k), p10lo(k)); }

PRIM_ALWAYS_INLINE Fixed192 load_fixed192(const uint64_t *p) { return (Fixed192){{p[0], p[1], p[2]}}; }
PRIM_ALWAYS_INLINE Fixed128 top128_fixed192(const uint64_t *p) { return pack_128_64x64(p[2], p[1]); }
PRIM_ALWAYS_INLINE Fixed192 of128_fixed192(u128 a) { return (Fixed192){{0, u128_lo(a), u128_hi(a)}}; }

PRIM_ALWAYS_INLINE Fixed192 add_fixed192(Fixed192 a, Fixed192 b, uint64_t *carry) {
    Fixed192 r;
    uint64_t c = addCarry64(0, a.w[0], b.w[0], &r.w[0]);
    c = addCarry64(c, a.w[1], b.w[1], &r.w[1]);
    *carry = addCarry64(c, a.w[2], b.w[2], &r.w[2]);
    return r;
}

PRIM_ALWAYS_INLINE Fixed192 sub_fixed192(Fixed192 a, Fixed192 b) {
    Fixed192 r;
    uint64_t c = subBorrow64(0, a.w[0], b.w[0], &r.w[0]);
    c = subBorrow64(c, a.w[1], b.w[1], &r.w[1]);
    subBorrow64(c, a.w[2], b.w[2], &r.w[2]);
    return r;
}

// The high 192 bits of a * b.
PRIM_ALWAYS_INLINE Fixed192 mul_fixed192(Fixed192 a, Fixed192 b) {
    uint64_t c, r1, r2, r3, r4;
    u128 t = u128_mul64(a.w[0], b.w[0]);
    t = u128_add64(u128_mul64(a.w[0], b.w[1]), u128_hi(t));
    r1 = u128_lo(t);
    t = u128_add64(u128_mul64(a.w[0], b.w[2]), u128_hi(t));
    r2 = u128_lo(t);
    r3 = u128_hi(t);
    t = u128_add64(u128_mul64(a.w[1], b.w[0]), r1);
    c = u128_hi(t);
    t = u128_add64(u128_add64(u128_mul64(a.w[1], b.w[1]), r2), c);
    r2 = u128_lo(t);
    c = u128_hi(t);
    t = u128_add64(u128_add64(u128_mul64(a.w[1], b.w[2]), r3), c);
    r3 = u128_lo(t);
    r4 = u128_hi(t);
    t = u128_add64(u128_mul64(a.w[2], b.w[0]), r2);
    c = u128_hi(t);
    t = u128_add64(u128_add64(u128_mul64(a.w[2], b.w[1]), r3), c);
    r3 = u128_lo(t);
    c = u128_hi(t);
    t = u128_add64(u128_add64(u128_mul64(a.w[2], b.w[2]), r4), c);
    return (Fixed192){{r3, u128_lo(t), u128_hi(t)}};
}

// The high 192 bits of a * a.
PRIM_ALWAYS_INLINE Fixed192 sqr_fixed192(Fixed192 a) {
    // The products of two different words, doubled, and the squares of the words.
    u128 t = u128_mul64(a.w[0], a.w[1]);
    uint64_t c1 = u128_lo(t);
    t = u128_add64(u128_mul64(a.w[0], a.w[2]), u128_hi(t));
    uint64_t c2 = u128_lo(t);
    t = u128_add64(u128_mul64(a.w[1], a.w[2]), u128_hi(t));
    uint64_t c3 = u128_lo(t), c4 = u128_hi(t);
    u128 s0 = u128_mul64(a.w[0], a.w[0]), s1 = u128_mul64(a.w[1], a.w[1]), s2 = u128_mul64(a.w[2], a.w[2]);
    uint64_t low;
    Fixed192 r;
    uint64_t c = addCarry64(0, c1 << 1, u128_hi(s0), &low);
    c = addCarry64(c, (c2 << 1) | (c1 >> 63), u128_lo(s1), &low);
    c = addCarry64(c, (c3 << 1) | (c2 >> 63), u128_hi(s1), &r.w[0]);
    c = addCarry64(c, (c4 << 1) | (c3 >> 63), u128_lo(s2), &r.w[1]);
    r.w[2] = u128_hi(s2) + (c4 >> 63) + c;
    return r;
}

// r[0 .. na+nb) = a * b
PRIM_ALWAYS_INLINE void mul_u64Array(uint64_t *r, const uint64_t *a, int na, const uint64_t *b, int nb) {
    for (int i = 0; i < na + nb; i++) r[i] = 0;
    for (int i = 0; i < na; i++) {
        uint64_t c = 0;
        for (int j = 0; j < nb; j++) {
            u128 t = u128_add64(u128_add64(u128_mul64(a[i], b[j]), r[i + j]), c);
            r[i + j] = u128_lo(t);
            c = u128_hi(t);
        }
        r[i + nb] = c;
    }
}

// r[0 .. 2n) = a * a, as mul_u64Array(r, a, n, a, n) gives it: the products of two different words
// once, doubled, then the squares of the words.
PRIM_ALWAYS_INLINE void sqr_u64Array(uint64_t *r, const uint64_t *a, int n) {
    for (int i = 0; i < 2 * n; i++) r[i] = 0;
    for (int i = 0; i < n; i++) {
        uint64_t c = 0;
        for (int j = i + 1; j < n; j++) {
            u128 t = u128_add64(u128_add64(u128_mul64(a[i], a[j]), r[i + j]), c);
            r[i + j] = u128_lo(t);
            c = u128_hi(t);
        }
        r[i + n] = c;
    }
    uint64_t top = 0, c = 0;
    for (int i = 0; i < 2 * n; i++) {
        uint64_t w = r[i];
        r[i] = (w << 1) | top;
        top = w >> 63;
    }
    for (int i = 0; i < n; i++) {
        u128 s = u128_mul64(a[i], a[i]);
        c = addCarry64(c, r[2 * i], u128_lo(s), &r[2 * i]);
        c = addCarry64(c, r[2 * i + 1], u128_hi(s), &r[2 * i + 1]);
    }
}

// r[0 .. n) = a[0 .. na) >> s
PRIM_ALWAYS_INLINE void shr_u64Array(uint64_t *r, int n, const uint64_t *a, int na, int s) {
    int ws = s >> 6, bs = s & 63;
    for (int i = 0; i < n; i++) {
        uint64_t lo = (i + ws < na) ? a[i + ws] : 0, hi = (i + ws + 1 < na) ? a[i + ws + 1] : 0;
        r[i] = (bs == 0) ? lo : ((lo >> bs) | (hi << (64 - bs)));
    }
}

PRIM_ALWAYS_INLINE void neg_u64Array(uint64_t *a, int n) {
    uint64_t b = 0;
    for (int i = 0; i < n; i++) {
        uint64_t v;
        b = subBorrow64(b, 0, a[i], &v);
        a[i] = v;
    }
}

// c * 10^q for c < 10^34 and -80 <= q < 0, as p / 2^(the return value).
PRIM_ALWAYS_INLINE int ofDecimal_u64Array(uint64_t p[7], u128 c, int q) {
    int j = (15 - q) >> 4;
    uint64_t m = p10lo(16 * j + q), cw[3];
    u128 t = u128_mul64(u128_lo(c), m);
    cw[0] = u128_lo(t);
    t = u128_add64(u128_mul64(u128_hi(c), m), u128_hi(t));
    cw[1] = u128_lo(t);
    cw[2] = u128_hi(t);
    mul_u64Array(p, cw, 3, FIXED_P10[j], 4);
    return FIXED_P10_SHIFT[j];
}

// |c * 10^q|, below 10^18 and at least 10^-35, as 256 fraction bits and an integer word
PRIM_ALWAYS_INLINE void ofDecimal_fixed64_256(uint64_t o[5], u128 c, int q) {
    if (q >= 0) {
        o[0] = o[1] = o[2] = o[3] = 0;
        o[4] = u128_lo(c) * p10lo(q);
    } else {
        uint64_t p[7];
        int sh = ofDecimal_u64Array(p, c, q);
        shr_u64Array(o, 5, p, 7, sh - 256);
    }
}

// floor(a / 10^k), k from 0 to 19, with a mod 10^k in *rem: reciprocal multiplies, no divide
PRIM_ALWAYS_INLINE u128 divPow10_q128r64_128(u128 a, int k, uint64_t *rem) {
    uint64_t hi, lo;
    udiv128by64_pow10(u128_hi(a), u128_lo(a), k, &hi, &lo, rem);
    return pack_128_64x64(hi, lo);
}

// floor((2^128 - 1) / 10^m), m from 1 to 38: 10^-m in 128 fraction bits, low by less than a bit
PRIM_ALWAYS_INLINE Fixed128 unitOverTen_fixed128(int m) {
    u128 a = pack_128_64x64(UINT64_MAX, UINT64_MAX);
    uint64_t r;
    if (m > 19) {
        a = divPow10_q128r64_128(a, 19, &r);
        m -= 19;
    }
    return divPow10_q128r64_128(a, m, &r);
}

// e^x for |x| = o, at most 14200, as y 10^k: y has 188 fraction bits, its error is below 6
// of the last, and it is 1 or a last bit less, to 10. False, never in practice, when r is
// not below ln 10 as computed.
PRIM_ALWAYS_INLINE bool expCore(uint64_t o[5], bool neg, Fixed192 *yOut, int *kOut) {
    uint64_t *f = o;
    int64_t whole = (int64_t)o[4];
    if (neg) { // x, rounded down
        whole = -whole - ((f[0] | f[1] | f[2] | f[3]) != 0);
        neg_u64Array(f, 4);
    }
    // k, then r in [0, ln 10). The estimate of k is off by at most 1.
    double t = ((double)whole + (double)f[3] * 0x1p-64) * 0.43429448190325182765;
    int64_t k = (int64_t)t;
    k -= ((double)k > t);
    uint64_t ak = (uint64_t)((k < 0) ? -k : k), kl[5], r[4], b = 0;
    mul_u64Array(kl, &ak, 1, FIXED_LN10, 4);
    int64_t ki = (int64_t)(2 * ak + kl[4]);
    if (k >= 0) {
        for (int i = 0; i < 4; i++) b = subBorrow64(b, f[i], kl[i], &r[i]);
        whole -= ki + (int64_t)b;
    } else {
        for (int i = 0; i < 4; i++) b = addCarry64(b, f[i], kl[i], &r[i]);
        whole += ki + (int64_t)b;
    }
    if (whole < 0) {
        k--;
        b = 0;
        for (int i = 0; i < 4; i++) b = addCarry64(b, r[i], FIXED_LN10[i], &r[i]);
        whole += 2 + (int64_t)b;
    } else if ((whole > 2) || ((whole == 2) && (r[3] > FIXED_LN10[3]))) {
        k++;
        b = 0;
        for (int i = 0; i < 4; i++) b = subBorrow64(b, r[i], FIXED_LN10[i], &r[i]);
        whole -= 2 + (int64_t)b;
    }
    // r = i1/4 + i2/32 + i3/256 + s, the s < 2^-8 being low by at most 1.1 last bits
    unsigned i1 = ((unsigned)whole << 2) | (unsigned)(r[3] >> 62);
    unsigned i2 = (unsigned)(r[3] >> 59) & 7, i3 = (unsigned)(r[3] >> 56) & 7;
    if (i1 > 9) return false;
    Fixed192 s = {{r[1], r[2], r[3] & ((UINT64_C(1) << 56) - 1)}};
    // e = e^s - 1 = s + s^2 (1/2! + s/3! + ... + s^18/20!). The high terms need 128 bits.
    u128 s2 = pack_128_64x64(s.w[2], s.w[1]), h = top128_fixed192(FIXED_FACT[20]);
    for (int n = 19; n >= 9; n--) h = u128_add(top128_fixed192(FIXED_FACT[n]), mul_fixed128(h, s2));
    Fixed192 p = of128_fixed192(h);
    uint64_t none;
    for (int n = 8; n >= 2; n--) p = add_fixed192(load_fixed192(FIXED_FACT[n]), mul_fixed192(p, s), &none);
    Fixed192 e = add_fixed192(s, mul_fixed192(sqr_fixed192(s), p), &none);
    // Last bits of error, all told: e below 2.7, m below 4.5 (2^-192); a below 1.9, and y
    // below 6 (2^-188). Times 10^33, that is below 2^-75 of a unit in the last place.
    Fixed192 m = load_fixed192(EXP_T3[i3]);
    m = add_fixed192(add_fixed192(m, e, &none), mul_fixed192(m, e), &none);
    Fixed192 a = load_fixed192(EXP_T1[i1]);
    a = add_fixed192(a, mul_fixed192(a, load_fixed192(EXP_T2[i2])), &none);
    *yOut = add_fixed192(a, mul_fixed192(a, m), &none);
    *kOut = (int)k;
    return true;
}

// The same times 10^n or, when less1, minus 1, as its 34 digits z * 10^e10 and whether the
// fraction after z is above a half; the error is below 2^-window of a unit. With less1 the
// result must be at least 10^33 (x at least 77). False when that does not decide the rounding,
// or near the ends of the range.
PRIM_ALWAYS_INLINE bool expFixed(uint64_t o[5], bool neg, int n, bool less1, int window, u128 *zOut,
                                 bool *aboveHalf, int *e10Out) {
    Fixed192 y;
    int k;
    if (!expCore(o, neg, &y, &k)) return false;
    uint64_t ten[2] = {p10lo(33), p10hi(33)}, w[5];
    mul_u64Array(w, y.w, 3, ten, 2);
    u128 z = pack_128_64x64((w[3] >> 60) | (w[4] << 4), (w[2] >> 60) | (w[3] << 4));
    u128 fr = pack_128_64x64((w[2] << 4) | (w[1] >> 60), (w[1] << 4) | (w[0] >> 60));
    if (less1) {
        if (k < 33) return false;
        // 1 is 10^(33 - k) of a unit: the whole unit at k = 33, a fraction of 128 bits up to
        // k = 71, and beyond that below the error.
        u128 one = pack_128_64x64(0, 0);
        if (k == 33) {
            z = u128_sub(z, pack_128_64x64(0, 1));
        } else if (k - 33 <= 38) {
            one = unitOverTen_fixed128(k - 33);
        }
        if (u128_lt(fr, one)) z = u128_sub(z, pack_128_64x64(0, 1));
        fr = u128_sub(fr, one);
    }
    u128 gap = u128_shl(pack_128_64x64(0, 1), 128 - window), half = pack_128_64x64(UINT64_C(1) << 63, 0);
    u128 gap2 = u128_add(gap, gap);
    if (u128_lt(u128_add(fr, gap), gap2) || u128_lt(u128_add(u128_sub(fr, half), gap), gap2)) return false;
    // The last exponent in range is left out, for rounding up to the next.
    int e10 = k + n - 33;
    if (u128_lt(z, powerOfTen128(33)) || !u128_lt(z, powerOfTen128(34)) || (e10 < -6176) || (e10 > 6110)) return false;
    *zOut = z;
    *aboveHalf = !u128_lt(fr, half);
    *e10Out = e10;
    return true;
}

// s += f
PRIM_ALWAYS_INLINE void addFraction(uint64_t s[4], const uint64_t f[3]) {
    uint64_t b = 0;
    for (int i = 0; i < 3; i++) b = addCarry64(b, s[i], f[i], &s[i]);
    s[3] += b;
}

// s += k (whole + f / 2^256), to within a last bit
PRIM_ALWAYS_INLINE void addMultiple(uint64_t s[4], const uint64_t f[4], uint64_t whole, int k) {
    uint64_t a = (uint64_t)((k < 0) ? -k : k), p[5], b = 0;
    mul_u64Array(p, &a, 1, f, 4);
    p[4] += whole * a;
    if (k >= 0) {
        for (int i = 0; i < 4; i++) b = addCarry64(b, s[i], p[i + 1], &s[i]);
    } else {
        for (int i = 0; i < 4; i++) b = subBorrow64(b, s[i], p[i + 1], &s[i]);
    }
}

// v = (1 + v) a / 2^bits - 1, exactly, with a / 2^bits just above 1 / (1 + v)
PRIM_ALWAYS_INLINE void shrink(uint64_t v[3], uint64_t a, int bits) {
    uint64_t w[4];
    mul_u64Array(w, &a, 1, v, 3);
    w[3] += a;
    for (int i = 0; i < 3; i++) v[i] = (w[i] >> bits) | (w[i + 1] << (64 - bits));
}

// s += ln(1 + v), to within 3 last bits. It overwrites v.
PRIM_ALWAYS_INLINE void lnCore(uint64_t v[3], uint64_t s[4]) {
    unsigned i = (unsigned)(v[2] >> 61);
    addFraction(s, LOG_T1[i]);
    shrink(v, LOG_A1[i], 6);
    i = (unsigned)(v[2] >> 58);
    addFraction(s, LOG_T2[i]);
    shrink(v, LOG_A2[i], 9);
    i = (unsigned)(v[2] >> 55);
    addFraction(s, LOG_T3[i]);
    shrink(v, LOG_A3[i], 12);
    // ln(1 + z) = z - z^2 (1/2 - z/3 + ... - z^23/25). The high terms need 128 bits.
    Fixed192 z = load_fixed192(v);
    u128 z2 = pack_128_64x64(z.w[2], z.w[1]), h = top128_fixed192(FIXED_INV[25]);
    for (int n = 24; n >= 9; n--) h = u128_sub(top128_fixed192(FIXED_INV[n]), mul_fixed128(h, z2));
    Fixed192 p = of128_fixed192(h);
    for (int n = 8; n >= 2; n--) p = sub_fixed192(load_fixed192(FIXED_INV[n]), mul_fixed192(p, z));
    Fixed192 l = sub_fixed192(z, mul_fixed192(sqr_fixed192(z), p));
    addFraction(s, l.w);
}

// |ln(1 + d * 10^q)| or, when neg, |ln(1 - d * 10^q)|, as m / 2^(the return value), for
// d * 10^q below 2^-16. The error is below 2^-187 of it.
PRIM_ALWAYS_INLINE int lnNear1(u128 d, int q, bool neg, uint64_t m[4]) {
    uint64_t p[7];
    int sh = ofDecimal_u64Array(p, d, q), top = 6;
    while (p[top] == 0) top--;
    int cut = 64 * top + bitLen_u64(p[top]) - 192;
    Fixed192 z, f; // |x - 1| = z / 2^(192 + g), and the same as a fraction
    shr_u64Array(z.w, 3, p, 7, cut);
    int g = sh - cut - 192;
    shr_u64Array(f.w, 3, z.w, 3, g);
    Fixed192 h = load_fixed192(FIXED_INV[13]);
    uint64_t carry = 0;
    for (int n = 12; n >= 2; n--) {
        Fixed192 t = mul_fixed192(h, f);
        h = neg ? add_fixed192(load_fixed192(FIXED_INV[n]), t, &carry) : sub_fixed192(load_fixed192(FIXED_INV[n]), t);
    }
    Fixed192 t = mul_fixed192(z, mul_fixed192(f, h));
    carry = 0;
    Fixed192 y = neg ? add_fixed192(z, t, &carry) : sub_fixed192(z, t);
    for (int i = 0; i < 3; i++) m[i] = y.w[i];
    m[3] = carry;
    return 192 + g;
}

#endif

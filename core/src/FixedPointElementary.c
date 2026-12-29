// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "FixedPointElementary.h"

#include "Finalize.h"         // finalize_128_ctxnull
#include "FixedPointExpLog.h" // ofDecimal_fixed64_256, expCore, expFixed, lnCore, lnNear1, addMultiple, *_u64Array
#include "Residue.h"

// Ported from decimal128-c-libbid 4003c4c: d128bid_exp, d128bid_exp10, d128bid_expm1 and
// expm1Near0 (src/bid128_exp.c); logAny, logNear1, firstDigit, d128bid_log1p, divideByLn2 and
// divideByLn10 (src/bid128_log.c); d128bid_fixed_decimal and d128bid_fixed_round
// (src/bid_fixed.c). Where c-libbid goes on to its 512-bit series or its wide path, or nudges
// a short number, these return false and the caller's multiple-precision path decides, except
// that the log of 1 + x nudges a tiny x as d128bid_log1p does (d128bid_nudge, src/bid_wide.c). 2^x is
// d128bid_exp2 (src/bid128_exp.c, 7180e91) without its whole numbers, which the caller takes. 2^x
// - 1, 10^x - 1 and the logs of 1 + x in bases 2 and 10, which c-libbid does not have, are its
// e^x - 1 on x ln 2 and x ln 10 and its ln(1 + x) divided as its log2 and log10 divide ln x.

// MARK: - Rounding

// m / 2^sh (m has n words, at most 9, sh at least 192) as its 34 digits z * 10^(*guess - 33),
// guess being the power of ten of the first digit, tried and corrected up to three times,
// and whether the fraction after z is above a half. False when the fraction is within
// 2^-window of 0 or of a half, so that the error might change the rounding.
bool fixedDecimal(u128 *zOut, bool *aboveHalf, const uint64_t *m, int n, int sh, int *guess, int window) {
    int d = *guess;
    uint64_t p[14] = {0}, o[7]; // o: 256 fraction bits, then 192 integer bits
    u128 z;
    for (int tries = 0;; tries++) {
        if ((tries == 4) || (d > 33) || (d < -42)) { return false; }
        uint64_t t[4];
        pow10_4(&t[0], &t[1], &t[2], &t[3], 33 - d);
        mul_u64Array(p + 1, m, n, t, 4); // and 64 more fraction bits, so that sh + 64 >= 256
        shr_u64Array(o, 7, p, n + 5, sh - 192);
        z = pack_128_64x64(o[5], o[4]);
        if ((o[6] != 0) || !u128_lt(z, powerOfTen128(34))) {
            d++;
        } else if (u128_lt(z, powerOfTen128(33))) {
            d--;
        } else {
            break;
        }
    }
    // The fraction is within the window of 0, a half or 1 when its bits after the first, up
    // to the window, are all equal.
    uint64_t f[4] = {o[0] << 1, (o[1] << 1) | (o[0] >> 63), (o[2] << 1) | (o[1] >> 63), (o[3] << 1) | (o[2] >> 63)};
    uint64_t ones = ~UINT64_C(0), all0 = 0, all1 = ones;
    for (int left = window - 1, i = 3; left > 0; left -= 64, i--) {
        uint64_t mask = (left >= 64) ? ones : ~(ones >> left);
        all0 |= f[i] & mask;
        all1 &= f[i] | ~mask;
    }
    if ((all0 == 0) || (all1 == ones)) { return false; }
    *guess = d;
    *zOut = z;
    *aboveHalf = (o[3] >> 63) != 0;
    return true;
}

// z * 10^e10 and a fraction after it that is neither 0 nor a half, rounded.
D128 roundFixed(bool neg, u128 z, bool aboveHalf, int e10, Round rounding, Context *ctxnull) {
    U128 coeff = {.dw0 = (int64_t)u128_lo(z), .dw1 = (int64_t)u128_hi(z)};
    return finalize_128_ctxnull(neg, e10, coeff, aboveHalf ? RESIDUE_GT_HALF : RESIDUE_LT_HALF, rounding, ctxnull);
}

// A result very slightly above (or, when !above, below) c * 10^q in magnitude, by less than a
// tenth of a unit in the 34th digit: d128bid_nudge (decimal128-c-libbid src/bid_wide.c).
D128 fixedNudge(bool neg, u128 c, int q, bool above, Round rounding, Context *ctxnull) {
    int pad = 34 - digitLen_u128(u128_lo(c), u128_hi(c));
    for (int k = pad; k > 0; k -= 19) { // c * 10^pad < 10^34, so no step overflows
        uint64_t t = p10lo((k < 19) ? k : 19);
        c = u128_add(u128_mul64(u128_lo(c), t), pack_128_64x64(u128_hi(c) * t, 0));
    }
    q -= pad;
    if (above) { return roundFixed(neg, c, false, q, rounding, ctxnull); }
    // 10^33 less a little is 10^34 - 1 tenths and a little
    if ((u128_hi(c) == p10hi(33)) && (u128_lo(c) == p10lo(33))) {
        c = powerOfTen128(34);
        q--;
    }
    return roundFixed(neg, u128_sub(c, pack_128_64x64(0, 1)), true, q, rounding, ctxnull);
}

// fixedDecimal, then rounded.
static bool fixedRound(D128 *out, const uint64_t *m, int n, int sh, int guess, bool neg, int window,
                       Round rounding, Context *ctxnull) {
    u128 z;
    bool aboveHalf;
    if (!fixedDecimal(&z, &aboveHalf, m, n, sh, &guess, window)) { return false; }
    *out = roundFixed(neg, z, aboveHalf, guess - 33, rounding, ctxnull);
    return true;
}

// The sign, the coefficient, the exponent and the power of ten of the first digit of a
// finite x.
typedef struct {
    bool neg;
    u128 c;
    int q, sci;
} FixedOperand;

static FixedOperand fixedOperand(D128 x) {
    U128 cx = d128_u128(x);
    FixedOperand a;
    a.neg = d128_signFlag(x);
    a.c = pack_128_64x64((uint64_t)cx.dw1, (uint64_t)cx.dw0);
    a.q = d128_qExp(x);
    a.sci = a.q + digitLen_u128((uint64_t)cx.dw0, (uint64_t)cx.dw1) - 1;
    return a;
}

// MARK: - exp and exp10

// Whether c * 10^q, at least 1 and below 10^4, is a whole number, and the number when it is.
static bool wholeNumber(uint64_t *w, u128 c, int q) {
    if (q >= 0) {
        *w = u128_lo(c) * p10lo(q);
        return true;
    }
    if ((u128_lo(c) & ((UINT64_C(1) << ((-q < 31) ? -q : 31)) - 1)) != 0) { return false; } // 2^-q divides c
    for (int k = -q; k > 0;) { // c / 10^-q, 19 digits at a time, while nothing is left over
        int step = (k < 19) ? k : 19;
        uint64_t r;
        u128 q = divPow10_q128r64_128(&r, c, step);
        if (r != 0) { return false; }
        c = q;
        k -= step;
    }
    *w = u128_lo(c);
    return true;
}

bool fixedPointExp(D128 *out, D128 x, Round rounding, Context *ctxnull) {
    FixedOperand a = fixedOperand(x);
    if ((a.sci > 4) || (a.sci < -35)) { return false; }
    uint64_t o[5];
    ofDecimal_fixed64_256(o, a.c, a.q);
    if (o[4] > 14200) { return false; }
    u128 z;
    bool aboveHalf;
    int e10;
    if (!expFixed(&z, &aboveHalf, &e10, o, a.neg, 0, false, 74)) { return false; }
    *out = roundFixed(false, z, aboveHalf, e10, rounding, ctxnull);
    return true;
}

bool fixedPointExp10(D128 *out, D128 x, Round rounding, Context *ctxnull) {
    FixedOperand a = fixedOperand(x);
    if ((a.sci > 3) || (a.sci < -35)) { return false; }
    // A whole x is the only exact one, and there is no half way.
    if (a.sci >= 0) {
        uint64_t w;
        if (wholeNumber(&w, a.c, a.q)) {
            int n = a.neg ? -(int)w : (int)w;
            if ((n < -6176) || (n > 6144)) { return false; }
            // The preferred exponent is 0 (IEEE 754-2019 9.2.2); this is as near as 34 digits allow.
            int zeros = (n <= 0) ? 0 : ((n < 33) ? n : 33);
            *out = d128_fromSignQExpCoeff(false, n - zeros,
                                          (U128){.dw0 = (int64_t)p10lo(zeros), .dw1 = (int64_t)p10hi(zeros)});
            return true;
        }
    }
    uint64_t o[5], p[9];
    ofDecimal_fixed64_256(o, a.c, a.q);
    // x = n + the fraction, which is then at least 0
    int n = (int)o[4];
    if (a.neg) {
        n = -n - ((o[0] | o[1] | o[2] | o[3]) != 0);
        neg_u64Array(o, 4);
    }
    if ((n > 6144) || (n < -6144)) { return false; }
    // Times ln 10. The error is below 2^-240.
    mul_u64Array(p, o, 4, FIXED_LN10, 4);
    uint64_t carry = 0;
    for (int i = 0; i < 4; i++) { // FIXED_LN10 is ln 10 - 2
        u128 t = u128_add64(u128_add64(pack_128_64x64(o[i] >> 63, o[i] << 1), p[i + 4]), carry);
        p[i + 4] = u128_lo(t);
        carry = u128_hi(t);
    }
    p[8] = carry;
    u128 z;
    bool aboveHalf;
    int e10;
    if (!expFixed(&z, &aboveHalf, &e10, p + 4, false, n, false, 74)) { return false; }
    *out = roundFixed(false, z, aboveHalf, e10, rounding, ctxnull);
    return true;
}

// o = o ln 2, o having 256 fraction bits and an integer word. It is low by less than 2^-240.
static void timesLn2(uint64_t o[5]) {
    uint64_t p[9];
    mul_u64Array(p, o, 5, FIXED_LN2, 4);
    for (int i = 0; i < 5; i++) { o[i] = p[i + 4]; }
}

bool fixedPointExp2(D128 *out, D128 x, Round rounding, Context *ctxnull) {
    FixedOperand a = fixedOperand(x);
    if ((a.sci > 4) || (a.sci < -35)) { return false; }
    // |x| ln 2. It is low by less than 2^-240.
    uint64_t o[5];
    ofDecimal_fixed64_256(o, a.c, a.q);
    timesLn2(o);
    if (o[4] > 14200) { return false; }
    u128 z;
    bool aboveHalf;
    int e10;
    if (!expFixed(&z, &aboveHalf, &e10, o, a.neg, 0, false, 74)) { return false; }
    *out = roundFixed(false, z, aboveHalf, e10, rounding, ctxnull);
    return true;
}

// MARK: - e^x - 1, 2^x - 1 and 10^x - 1

// o = o ln 10, o having 256 fraction bits and an integer word. It is low by less than 2^-240.
static void timesLn10(uint64_t o[5]) {
    uint64_t p[9];
    mul_u64Array(p, o, 5, FIXED_LN10, 4);
    uint64_t carry = 0;
    for (int i = 0; i < 5; i++) { // FIXED_LN10 is ln 10 - 2; the integer word stays below 2^15
        u128 t = u128_add64(u128_add64(pack_128_64x64(o[i] >> 63, o[i] << 1), p[i + 4]), carry);
        o[i] = u128_lo(t);
        carry = u128_hi(t);
    }
}

// e^u - 1 for |u| = p / 2^sh below 2^-16 (p has n words, at most 12): the series, with 192
// bits kept after the leading zeros. The error is below 2^-187 of the result.
static bool expMinusOneNear0(D128 *out, bool neg, const uint64_t *p, int n, int sh, int guess, Round rounding,
                             Context *ctxnull) {
    int top = n - 1;
    while (p[top] == 0) { top--; }
    int cut = 64 * top + bitLen_u64(p[top]) - 192;
    Fixed192 z, f; // |u| = z / 2^(192 + g), and the same as a fraction
    shr_u64Array(z.w, 3, p, n, cut);
    int g = sh - cut - 192;
    shr_u64Array(f.w, 3, z.w, 3, g);
    Fixed192 h = load_fixed192(FIXED_FACT[13]);
    uint64_t carry = 0;
    for (int k = 12; k >= 2; k--) {
        Fixed192 t = mul_fixed192(h, f);
        h = neg ? sub_fixed192(load_fixed192(FIXED_FACT[k]), t) : add_fixed192(&carry, load_fixed192(FIXED_FACT[k]), t);
    }
    Fixed192 t = mul_fixed192(z, mul_fixed192(f, h));
    carry = 0;
    Fixed192 y = neg ? sub_fixed192(z, t) : add_fixed192(&carry, z, t);
    uint64_t m[4] = {y.w[0], y.w[1], y.w[2], carry};
    return fixedRound(out, m, 4, 192 + g, guess, neg, 70, rounding, ctxnull);
}

bool fixedPointExpMinusOne(D128 *out, D128 x, int base, Round rounding, Context *ctxnull) {
    FixedOperand a = fixedOperand(x);
    if ((a.sci > ((base == FIXED_POINT_BASE_10) ? 3 : 4)) || (a.sci < -35)) { return false; }
    uint64_t o[5];
    ofDecimal_fixed64_256(o, a.c, a.q);
    if (base == FIXED_POINT_BASE_10) { timesLn10(o); }
    if (base == FIXED_POINT_BASE_2) { timesLn2(o); }
    if ((o[4] == 0) && ((o[3] >> 48) == 0)) {
        // |u| below 2^-16, which makes x below 1, so q < 0: |x| = p / 2^sh exactly, and for
        // 2^x - 1 and 10^x - 1, |u| = |x| ln base = p (ln base) / 2^(sh + 256), FIXED_LN2 being
        // ln 2 and FIXED_LN10 ln 10 - 2.
        uint64_t p[12];
        int sh = ofDecimal_u64Array(p, a.c, a.q);
        if (base == FIXED_POINT_BASE_E) { return expMinusOneNear0(out, a.neg, p, 7, sh, a.sci, rounding, ctxnull); }
        uint64_t ln[5] = {FIXED_LN2[0], FIXED_LN2[1], FIXED_LN2[2], FIXED_LN2[3], 0}, w[12];
        if (base == FIXED_POINT_BASE_10) {
            for (int i = 0; i < 4; i++) { ln[i] = FIXED_LN10[i]; }
            ln[4] = 2;
        }
        mul_u64Array(w, p, 7, ln, 5);
        return expMinusOneNear0(out, a.neg, w, 12, sh + 256, a.sci, rounding, ctxnull);
    }
    u128 z;
    bool aboveHalf;
    int e10;
    if (a.neg ? (o[4] >= 85) : (o[4] >= 77)) {
        if (a.neg) { // e^-85 < 10^-36: -1 and less than a half unit above it
            *out = roundFixed(true, u128_sub(powerOfTen128(34), pack_128_64x64(0, 1)), true, -34, rounding, ctxnull);
            return true;
        }
        if ((o[4] > 14200) || !expFixed(&z, &aboveHalf, &e10, o, false, 0, true, 74)) { return false; }
        *out = roundFixed(false, z, aboveHalf, e10, rounding, ctxnull);
        return true;
    }
    Fixed192 y;
    int k;
    if (!expCore(&y, &k, o, a.neg)) { return false; }
    // |e^u - 1|, 192 fraction bits. The error is below 2^-185 (e^u), and |u| is at least 2^-16,
    // so that is below 2^-55 of a unit in the last place.
    uint64_t m[6] = {0};
    int guess;
    if (k >= 0) {
        uint64_t ten[2] = {p10lo(k), p10hi(k)}, w[5];
        mul_u64Array(w, y.w, 3, ten, 2);
        for (int i = 0; i < 6; i++) { m[i] = ((i < 5) ? w[i] << 4 : 0) | ((i > 0) ? w[i - 1] >> 60 : 0); }
        u128 whole = u128_sub(pack_128_64x64(m[4], m[3]), pack_128_64x64(0, 1));
        m[3] = u128_lo(whole);
        m[4] = u128_hi(whole);
        guess = (k > 0) ? k : ((a.sci < 0) ? a.sci : 0);
    } else {
        int j = (15 - k) >> 4;
        uint64_t unit = p10lo(16 * j + k), scaled[4], w[8], b = 0;
        mul_u64Array(scaled, y.w, 3, &unit, 1);
        mul_u64Array(w, scaled, 4, FIXED_P10[j], 4);
        shr_u64Array(m, 3, w, 8, 188 + FIXED_P10_SHIFT[j] - 192);
        for (int i = 0; i < 3; i++) { b = subBorrow64(&m[i], b, 0, m[i]); }
        guess = (a.sci < 0) ? a.sci : -1;
    }
    return fixedRound(out, m, 6, 192, guess, a.neg, 55, rounding, ctxnull);
}

// MARK: - Logarithms

// s = s / ln 2, half as large: 1 / ln 2 < 2, taken with 255 fraction bits
static void divideByLn2(uint64_t s[4]) {
    uint64_t p[8];
    mul_u64Array(p, s, 4, FIXED_INVLN2_511 + 4, 4);
    for (int i = 0; i < 4; i++) { s[i] = p[i + 4]; }
}

// s = s / ln 10
static void divideByLn10(uint64_t s[4]) {
    uint64_t p[8];
    mul_u64Array(p, s, 4, FIXED_INVLN10_512 + 4, 4);
    for (int i = 0; i < 4; i++) { s[i] = p[i + 4]; }
}

// s = s / ln base, for s with 192 fraction bits
static void divideByLnBase(uint64_t s[4], int base) {
    if (base == FIXED_POINT_BASE_10) {
        divideByLn10(s);
    } else if (base == FIXED_POINT_BASE_2) {
        divideByLn2(s);
        s[3] = (s[3] << 1) | (s[2] >> 63); // and not half as large
        s[2] = (s[2] << 1) | (s[1] >> 63);
        s[1] = (s[1] << 1) | (s[0] >> 63);
        s[0] <<= 1;
    }
}

// The power of ten of the first digit of s, which has 192 fraction bits; not below -6
static int firstDigit(const uint64_t s[4]) {
    int d = (s[3] >= 1000) ? 3 : ((s[3] >= 100) ? 2 : ((s[3] >= 10) ? 1 : 0));
    for (uint64_t t = s[2]; (s[3] == 0) && (d > -6);) { // after the point
        u128 u = u128_mul64(t, 10);
        d--;
        if (u128_hi(u) != 0) { break; }
        t = u128_lo(u);
    }
    return d;
}

// The log of 1 + d * 10^q or, when neg, of 1 - d * 10^q, both below 2^-16: the series, with
// 192 bits kept after the leading zeros. The error is below 2^-187 of the result.
static bool logNear1(D128 *out, int base, u128 d, int q, bool neg, Round rounding, Context *ctxnull) {
    uint64_t m[4];
    int shift = lnNear1(m, d, q, neg);
    int guess = q + digitLen_u128(u128_lo(d), u128_hi(d)) - 1;
    if (base == FIXED_POINT_BASE_2) {
        divideByLn2(m);
        shift--;
    } else if (base == FIXED_POINT_BASE_10) {
        divideByLn10(m);
    }
    return fixedRound(out, m, 4, shift, guess, neg, 70, rounding, ctxnull);
}

// s, the log of x, rounded. Below 6 last bits of error, and 10 in base 2. |ln x| >= 2^-17
// here, so that is below 2^-62 of a unit in the last place. In base 10 both are smaller by
// ln 10, but for the last bit lost by the division.
static bool roundLog(D128 *out, uint64_t s[4], int base, Round rounding, Context *ctxnull) {
    bool neg = (int64_t)s[3] < 0;
    if (neg) { neg_u64Array(s, 4); }
    divideByLnBase(s, base);
    return fixedRound(out, s, 4, 192, firstDigit(s), neg, 58, rounding, ctxnull);
}

bool fixedPointLog(D128 *out, D128 x, int base, Round rounding, Context *ctxnull) {
    FixedOperand a = fixedOperand(x);
    if ((a.q <= 0) && (a.q >= -34)) {
        u128 one = powerOfTen128(-a.q);
        bool below = u128_lt(a.c, one);
        u128 d = below ? u128_sub(one, a.c) : u128_sub(a.c, one);
        if (u128_is0(d)) { return false; } // x = 1
        if (u128_lt(d, u128_shr(one, 16))) { return logNear1(out, base, d, a.q, below, rounding, ctxnull); }
    }
    // x = 10^q 2^e (1 + v)
    int e = ((u128_hi(a.c) != 0) ? 64 + bitLen_u64(u128_hi(a.c)) : bitLen_u64(u128_lo(a.c))) - 1;
    u128 cf = (e == 0) ? pack_128_64x64(0, 0) : u128_shl(a.c, 128 - e);
    uint64_t v[3] = {0, u128_lo(cf), u128_hi(cf)}, s[4] = {0};
    addMultiple(s, FIXED_LN10, 2, a.q);
    addMultiple(s, FIXED_LN2, 0, e);
    lnCore(v, s);
    return roundLog(out, s, base, rounding, ctxnull);
}

bool fixedPointLogOnePlus(D128 *out, D128 x, int base, Round rounding, Context *ctxnull) {
    FixedOperand a = fixedOperand(x);
    if (a.sci < -35) { // ln(1 + x) is x - x^2 / 2: x nudged; in base 2 or 10 it is not
        if (base != FIXED_POINT_BASE_E) { return false; }
        *out = fixedNudge(a.neg, a.c, a.q, a.neg, rounding, ctxnull);
        return true;
    }
    int q = a.q;
    uint64_t w[7] = {u128_lo(a.c), u128_hi(a.c), 0, 0, 0, 0, 0}; // 1 + x = w * 10^q, exactly
    if (q < -38) { // so |x| is below 10^-5
        return logNear1(out, base, a.c, q, a.neg, rounding, ctxnull);
    }
    if (q < 0) {
        u128 one = powerOfTen128(-q);
        if (u128_lt(a.c, u128_shr(one, 16))) { return logNear1(out, base, a.c, q, a.neg, rounding, ctxnull); }
        if (a.neg && !u128_lt(a.c, one)) { return false; } // x <= -1: the caller's
        one = a.neg ? u128_sub(one, a.c) : u128_add(one, a.c);
        w[0] = u128_lo(one);
        w[1] = u128_hi(one);
    } else if (a.neg) {
        return false; // x <= -1: the caller's
    } else if (a.sci < 57) { // and beyond that, 1 is too small to matter
        uint64_t t[4], b = 1, cw[2] = {u128_lo(a.c), u128_hi(a.c)};
        pow10_4(&t[0], &t[1], &t[2], &t[3], q);
        mul_u64Array(w, cw, 2, t, 4);
        for (int i = 0; i < 3; i++) { b = addCarry64(&w[i], b, w[i], 0); }
        q = 0;
    }
    // w = 2^e (1 + v), w below 2^192
    int top = 2;
    while (w[top] == 0) { top--; }
    int e = 64 * top + bitLen_u64(w[top]) - 1;
    uint64_t v[3], wide[6] = {0, 0, 0, w[0], w[1], w[2]}, s[4] = {0};
    shr_u64Array(v, 3, wide, 6, e);
    addMultiple(s, FIXED_LN10, 2, q);
    addMultiple(s, FIXED_LN2, 0, e);
    lnCore(v, s);
    return roundLog(out, s, base, rounding, ctxnull); // the error is as for the log of x
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "FixedPointHyperbolic.h"

#include <math.h> // floor, frexp, ldexp, sqrt

#include "CalcBitLenDigitLen.h"   // digitLen_u128
#include "Finalize.h"             // finalizeOverflow_ctxnull
#include "FixedPointElementary.h" // fixedDecimal, roundFixed, fixedNudge
#include "FixedPointExpLog.h"     // ofDecimal_fixed64_256, expCore, expFixed, lnCore, addMultiple, *_u64Array

#include "Base2FloatArithmetic.h"

// Error bounds. A value v with a relative error below 2^-R, rounded to 34 digits (v below 10^34
// units, 10^34 < 2^113), is off by less than 2^(113 - R) of a unit: fixedDecimal's window is R -
// 114. expCore's e^|x| = y 10^k has y in [1, 10) and an error below 6 of its 188 fraction bits, a
// relative error below 2^-185.4; the 4-word arithmetic adds a few in 2^-250 at each step. lnCore's
// s = ln v has an absolute error below 6 of its 192 fraction bits, 2^-189.4, all told.

// |x| = c 10^q as a 4-word number, from c times or divided by 19 digits at a time: |q| at most 76.
static Base2Float decimalValue(u128 c, int q) { return pow10_base2Float(4, of128_base2Float(4, c), q); }

// y 10^k from expCore: y has 188 fraction bits.
static Base2Float expValue(Fixed192 y, int k) {
    uint64_t w[5] = {0, 0, y.w[0], y.w[1], y.w[2]};
    return pow10_base2Float(4, norm_base2Float(4, w, 5, 4, false), k);
}

// v, at least 10^-42 and below 2^128, rounded, its error being below 2^-window of a unit.
static bool roundValue(D128 *out, Base2Float v, int window, bool neg, Round rounding, Context *ctxnull) {
    if (window < 20) { return false; }
    uint64_t m[5] = {0, v.w[0], v.w[1], v.w[2], v.w[3]}; // v = m / 2^(320 - v.e)
    int guess = (int)floor(((double)v.e - 1) * 0.30102999566398120);
    u128 z;
    bool aboveHalf;
    if (!fixedDecimal(&z, &aboveHalf, m, 5, 320 - v.e, &guess, window)) { return false; }
    *out = roundFixed(neg, z, aboveHalf, guess - 33, rounding, ctxnull);
    return true;
}

// s = ln v, for v at least 1: 192 fraction bits and a whole word.
static void lnOfValue(uint64_t s[4], Base2Float v) {
    // v = 2^(e - 1) (1 + f), f being the 192 bits after the first
    uint64_t f[3] = {(v.w[1] << 1) | (v.w[0] >> 63), (v.w[2] << 1) | (v.w[1] >> 63), (v.w[3] << 1) | (v.w[2] >> 63)};
    s[0] = s[1] = s[2] = s[3] = 0;
    addMultiple(s, FIXED_LN2, 0, v.e - 1);
    lnCore(f, s);
}

// s = ln 2|x| for |x| = c 10^q at least 10^30, which is asinh |x| and acosh |x| but for 1/(4x^2),
// below 2^-199.
static void lnOfTwice(uint64_t s[4], u128 c, int q) {
    int e = ((u128_hi(c) != 0) ? 64 + bitLen_u64(u128_hi(c)) : bitLen_u64(u128_lo(c))) - 1;
    u128 cf = (e == 0) ? pack_128_64x64(0, 0) : u128_shl(c, 128 - e); // c = 2^e (1 + v)
    uint64_t v[3] = {0, u128_lo(cf), u128_hi(cf)};
    s[0] = s[1] = s[2] = s[3] = 0;
    addMultiple(s, FIXED_LN10, 2, q);
    addMultiple(s, FIXED_LN2, 0, e + 1);
    lnCore(v, s);
}

// s, a logarithm with an absolute error below 2^-189.4 and at least 2^-190, or, when halve, half
// of it, rounded.
static bool roundLog(D128 *out, uint64_t s[4], bool halve, bool neg, Round rounding, Context *ctxnull) {
    int top = 3;
    while ((top > 0) && (s[top] == 0)) { top--; }
    int b = 64 * top + bitLen_u64(s[top]); // s is in [2^(b - 193), 2^(b - 192)): R = b - 4
    if (halve) {
        for (int i = 0; i < 3; i++) { s[i] = (s[i] >> 1) | (s[i + 1] << 63); }
        s[3] >>= 1;
        b--;
    }
    int window = b - 118;
    if (window < 20) { return false; }
    if (window > 100) { window = 100; }
    int guess = (int)floor((double)(b - 193) * 0.30102999566398120);
    u128 z;
    bool aboveHalf;
    if (!fixedDecimal(&z, &aboveHalf, s, 4, 192, &guess, window)) { return false; }
    *out = roundFixed(neg, z, aboveHalf, guess - 33, rounding, ctxnull);
    return true;
}

// The odd series near 0, for |x| below 2^-16: seven terms leave out less than 2^-224 of it.
// sinh x / x = 1 + x^2/3! + x^4/5! + ...
static Base2Float sinhOverX(Base2Float x2) {
    Base2Float one = of_base2Float(4, 1), s = one;
    for (uint64_t n = 7; n >= 1; n--) { s = add_base2Float(4, one, divw_base2Float(4, mul_base2Float(4, x2, s), (2 * n) * (2 * n + 1))); }
    return s;
}

// cosh x = 1 + x^2/2! + x^4/4! + ...
static Base2Float coshSeries(Base2Float x2) {
    Base2Float one = of_base2Float(4, 1), s = one;
    for (uint64_t n = 7; n >= 1; n--) { s = add_base2Float(4, one, divw_base2Float(4, mul_base2Float(4, x2, s), (2 * n - 1) * (2 * n))); }
    return s;
}

// asinh x / x = 1 - x^2/6 + 3x^4/40 - ..., the ratio of the terms being -x^2 (2n - 1)^2 / (2n (2n + 1))
static Base2Float asinhOverX(Base2Float x2) {
    Base2Float one = of_base2Float(4, 1), s = one;
    for (uint64_t n = 7; n >= 1; n--) {
        s = sub_base2Float(4, one, divw_base2Float(4, mulw_base2Float(4, mul_base2Float(4, x2, s), (2 * n - 1) * (2 * n - 1)), (2 * n) * (2 * n + 1)));
    }
    return s;
}

// atanh x / x = 1 + x^2/3 + x^4/5 + ..., the ratio of the terms being x^2 (2n - 1) / (2n + 1)
static Base2Float atanhOverX(Base2Float x2) {
    Base2Float one = of_base2Float(4, 1), s = one;
    for (uint64_t n = 7; n >= 1; n--) { s = add_base2Float(4, one, divw_base2Float(4, mulw_base2Float(4, mul_base2Float(4, x2, s), 2 * n - 1), 2 * n + 1)); }
    return s;
}

// The series near 0. Each 4-word step is low by less than 2^-255 of its value, and the series
// leave out less than 2^-224: R is above 244, so the window can be 130. It must be that wide for
// a short x, whose first terms can be exact in 34 digits: cosh 4E-16 = 1 + 8E-32 + 6.7E-64.
static bool nearZero(D128 *out, HyperbolicFunction fn, bool neg, Base2Float x, Round rounding, Context *ctxnull) {
    Base2Float x2 = sqr_base2Float(4, x), v;
    switch (fn) {
    case HYPERBOLIC_FUNCTION_SINH: v = mul_base2Float(4, x, sinhOverX(x2)); break;
    case HYPERBOLIC_FUNCTION_COSH: v = coshSeries(x2); break;
    case HYPERBOLIC_FUNCTION_TANH: v = div_base2Float(4, mul_base2Float(4, x, sinhOverX(x2)), coshSeries(x2)); break;
    case HYPERBOLIC_FUNCTION_ASINH: v = mul_base2Float(4, x, asinhOverX(x2)); break;
    default: v = mul_base2Float(4, x, atanhOverX(x2)); break; // atanh
    }
    return roundValue(out, v, 130, neg, rounding, ctxnull);
}

// sinh, cosh and tanh
static bool expBased(D128 *out, HyperbolicFunction fn, bool neg, u128 c, int q, Round rounding, Context *ctxnull) {
    uint64_t o[5];
    ofDecimal_fixed64_256(o, c, q); // |x|, below 10^5 here, and at least 10^-20
    if ((o[4] == 0) && ((o[3] >> 48) == 0)) { // below 2^-16
        return nearZero(out, fn, neg, decimalValue(c, q), rounding, ctxnull);
    }
    if (fn == HYPERBOLIC_FUNCTION_TANH) {
        if (o[4] >= 40) { // 1 - 2e^-2|x| (1 - ...), and 2e^-80 is below half a unit below 1
            *out = fixedNudge(neg, pack_128_64x64(0, 1), 0, false, rounding, ctxnull);
            return true;
        }
        // tanh |x| = 1 - 2 / (e^2|x| + 1). With t its value, the error is below 2^-185.3 (1 - t):
        // R = 184.3 + t.e.
        for (int i = 4; i > 0; i--) { o[i] = (o[i] << 1) | (o[i - 1] >> 63); }
        o[0] <<= 1;
        Fixed192 y;
        int k;
        if (!expCore(&y, &k, o, false)) { return false; }
        Base2Float one = of_base2Float(4, 1), t = sub_base2Float(4, one, scale_base2Float(inv_base2Float(4, add_base2Float(4, expValue(y, k), one)), 1));
        return roundValue(out, t, 69 + t.e, neg, rounding, ctxnull);
    }
    if (o[4] >= 70) { // e^|x| / 2 = e^(|x| - ln 2): e^-|x| is below 2^-89 of a unit, and expFixed's error 2^-75
        if (o[4] >= 14200) { // e^14200 / 2 is above 10^6166
            *out = finalizeOverflow_ctxnull(neg, rounding, ctxnull);
            return true;
        }
        uint64_t b = 0;
        for (int i = 0; i < 4; i++) { b = subBorrow64(&o[i], b, o[i], FIXED_LN2[i]); }
        o[4] -= b;
        u128 z;
        bool aboveHalf;
        int e10;
        if (!expFixed(&z, &aboveHalf, &e10, o, false, 0, false, 74)) { return false; }
        *out = roundFixed(neg, z, aboveHalf, e10, rounding, ctxnull);
        return true;
    }
    // (e^|x| -+ e^-|x|) / 2. The error of each is below 2^-185.4 of it: for the difference d and
    // the sum s, below 2^-185.4 s, so R = 184.4 - (s.e - d.e).
    uint64_t o2[5] = {o[0], o[1], o[2], o[3], o[4]};
    Fixed192 y1, y2;
    int k1, k2;
    if (!expCore(&y1, &k1, o, false) || !expCore(&y2, &k2, o2, true)) { return false; }
    Base2Float e1 = expValue(y1, k1), e2 = expValue(y2, k2), sum = add_base2Float(4, e1, e2);
    if (fn == HYPERBOLIC_FUNCTION_COSH) { return roundValue(out, scale_base2Float(sum, -1), 69, false, rounding, ctxnull); }
    Base2Float d = sub_base2Float(4, e1, e2);
    return roundValue(out, scale_base2Float(d, -1), 69 - (sum.e - d.e), neg, rounding, ctxnull);
}

// asinh, acosh and atanh
static bool lnBased(D128 *out, HyperbolicFunction fn, bool neg, u128 c, int q, Round rounding, Context *ctxnull) {
    int sci = q + digitLen_u128(u128_lo(c), u128_hi(c)) - 1;
    uint64_t s[4];
    if (sci >= 30) { // asinh or acosh: ln 2|x|
        lnOfTwice(s, c, q);
        return roundLog(out, s, false, neg, rounding, ctxnull);
    }
    Base2Float x = decimalValue(c, q), one = of_base2Float(4, 1);
    if ((fn != HYPERBOLIC_FUNCTION_ACOSH) && (x.e <= -16)) { return nearZero(out, fn, neg, x, rounding, ctxnull); } // below 2^-16
    if (fn == HYPERBOLIC_FUNCTION_ASINH) {
        lnOfValue(s, add_base2Float(4, x, sqrt_base2Float(4, add_base2Float(4, sqr_base2Float(4, x), one)))); // ln(|x| + sqrt(x^2 + 1))
        return roundLog(out, s, false, neg, rounding, ctxnull);
    }
    // |x - 1|, exactly when q is from -34 to 0
    Base2Float less = ((q <= 0) && (q >= -34))
                  ? decimalValue(u128_lt(c, powerOfTen128(-q)) ? u128_sub(powerOfTen128(-q), c) : u128_sub(c, powerOfTen128(-q)), q)
                  : sub_base2Float(4, x, one);
    less.neg = false;
    if ((fn == HYPERBOLIC_FUNCTION_ACOSH) && (less.e <= -16)) { // d = x - 1 below 2^-16: 2 asinh sqrt(d/2), as nearZero
        Base2Float half = scale_base2Float(less, -1), y = sqrt_base2Float(4, half);
        return roundValue(out, scale_base2Float(mul_base2Float(4, y, asinhOverX(half)), 1), 130, false, rounding, ctxnull);
    }
    if (fn == HYPERBOLIC_FUNCTION_ACOSH) { // ln(1 + d + sqrt(d (d + 2))), d = x - 1
        lnOfValue(s, add_base2Float(4, one, add_base2Float(4, less, sqrt_base2Float(4, mul_base2Float(4, less, add_base2Float(4, less, of_base2Float(4, 2)))))));
        return roundLog(out, s, false, false, rounding, ctxnull);
    }
    lnOfValue(s, div_base2Float(4, add_base2Float(4, one, x), less)); // atanh: ln((1 + |x|) / (1 - |x|)) / 2
    return roundLog(out, s, true, neg, rounding, ctxnull);
}

bool fixedPointHyperbolic(D128 *out, HyperbolicFunction fn, bool neg, u128 c, int q, Round rounding, Context *ctxnull) {
    if ((fn == HYPERBOLIC_FUNCTION_SINH) || (fn == HYPERBOLIC_FUNCTION_COSH) || (fn == HYPERBOLIC_FUNCTION_TANH)) {
        return expBased(out, fn, neg, c, q, rounding, ctxnull);
    }
    return lnBased(out, fn, neg, c, q, rounding, ctxnull);
}

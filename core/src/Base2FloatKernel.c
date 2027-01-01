// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "Base2FloatKernel.h"

#include <math.h> // atan, floor, frexp, ldexp, log, sqrt

#include "Finalize.h" // finalize_128_ctxnull
#include "Residue.h"
#include "Base2FloatArithmetic.h"
#include "Base2FloatTables.h"


// The base-2 float kernel in Base2Float (Base2FloatArithmetic.h): simple and slow, for what the
// fixed-point paths do not decide. Each function takes the word count bn; the entries at the end
// try 6 words (384 bits), then 12 (768). Ported from decimal128-c-libbid 648b420
// (src/bid_wide_impl.h): exp, ln, the rounding test, the hyperbolic functions, its trig functions
// and its inverse trig functions (angle), to which the half-revolution forms are added.
// Each operation is right to a few last bits; base2FloatSafeBitCount leaves 80 bits for all of them.

// The bits of a bn-word result that are right: 80 are left for the error of the operations.
static inline int base2FloatSafeBitCount(int bn) { return 64 * bn - 80; }

static Base2Float exp_base2Float(int bn, Base2Float a) { // |a| below 2^20
    if (isZero_base2Float(bn, &a) || (a.e < -64 * bn)) { return add_base2Float(bn, of_base2Float(bn, 1), a); }
    int k = (int)floor(toDouble_base2Float(bn, (a.e < -900) ? of_base2Float(bn, 0) : a) * 1.4426950408889634 + 0.5);
    Base2Float r = sub_base2Float(bn, a, scale_base2Float(mulw_base2Float(bn, load_base2Float(bn, BASE2_FLOAT_LN2, 0), (uint64_t)((k < 0) ? -k : k)), 0));
    if (k < 0) { r = add_base2Float(bn, a, mulw_base2Float(bn, load_base2Float(bn, BASE2_FLOAT_LN2, 0), (uint64_t)-k)); }
    r.e -= 12;
    Base2Float s = of_base2Float(bn, 1);
    for (int n = 64 * bn / 12; n >= 1; n--) { s = add_base2Float(bn, of_base2Float(bn, 1), divw_base2Float(bn, mul_base2Float(bn, s, r), (uint64_t)n)); }
    for (int i = 0; i < 12; i++) { s = sqr_base2Float(bn, s); }
    return scale_base2Float(s, k);
}

static Base2Float ln_base2Float(int bn, Base2Float a) { // a > 0
    int k = a.e;
    a.e = 0;
    if (toDouble_base2Float(bn, a) < 0.7) {
        a.e = 1;
        k--;
    }
    Base2Float y = ofDouble_base2Float(bn, log(toDouble_base2Float(bn, a)));
    Base2Float t = sub_base2Float(bn, mul_base2Float(bn, a, exp_base2Float(bn, negate_base2Float(y))), of_base2Float(bn, 1)), s = of_base2Float(bn, 0);
    if (!isZero_base2Float(bn, &t)) {
        for (int n = 64 * bn / -t.e + 2; n >= 1; n--) { s = sub_base2Float(bn, divw_base2Float(bn, of_base2Float(bn, 1), (uint64_t)n), mul_base2Float(bn, t, s)); }
        s = mul_base2Float(bn, s, t);
    }
    Base2Float l = mulw_base2Float(bn, load_base2Float(bn, BASE2_FLOAT_LN2, 0), (uint64_t)((k < 0) ? -k : k));
    l.neg = k < 0;
    // Near 1, where they would cancel, k is 0.
    return add_base2Float(bn, l, add_base2Float(bn, y, s));
}

// Rounds v, whose error is below 2^(v.e - safe). False when undecided; 12 words take the result
// as it is.
static bool round_base2Float(int bn, Base2Float v, int safe, Round rounding, Context *ctxnull, D128 *out) {
    if (isZero_base2Float(bn, &v) || ((safe < 130) && (bn != 12))) { return false; }
    bool neg = v.neg;
    v.neg = false;
    int d = (int)floor(((double)v.e - 1) * 0.30102999566398120);
    for (int tries = 0; tries < 4; tries++) {
        Base2Float y = pow10_base2Float(bn, v, 33 - d);
        if ((y.e < 100) || (y.e > 127)) { return false; } // y is near 10^33 to 10^34
        uint64_t o[BASE2_FLOAT_WORD_COUNT + 2], a[BASE2_FLOAT_WORD_COUNT + 2] = {0};
        for (int i = 0; i < bn; i++) { a[i] = y.w[i]; }
        // the value is a / 2^(64 bn - y.e): the integer, and the 256 bits below it
        shr_u64Array(o, 6, a, bn, (64 * bn - y.e - 256 < 0) ? 0 : 64 * bn - y.e - 256);
        u128 z = pack_128_64x64(o[5], o[4]);
        if (!u128_lt(z, powerOfTen128(34))) {
            d++;
            continue;
        }
        if (u128_lt(z, powerOfTen128(33))) {
            d--;
            continue;
        }
        uint64_t f[4] = {o[0] << 1, (o[1] << 1) | (o[0] >> 63), (o[2] << 1) | (o[1] >> 63), (o[3] << 1) | (o[2] >> 63)};
        int window = safe - y.e;
        if (window > 250) { window = 250; }
        uint64_t ones = ~UINT64_C(0), all0 = 0, all1 = ones;
        for (int left = window - 1, i = 3; (left > 0) && (i >= 0); left -= 64, i--) {
            uint64_t mask = (left >= 64) ? ones : ~(ones >> left);
            all0 |= f[i] & mask;
            all1 &= f[i] | ~mask;
        }
        if (((window < 8) || (all0 == 0) || (all1 == ones)) && (bn != 12)) { return false; }
        U128 coeff = {.dw0 = (int64_t)u128_lo(z), .dw1 = (int64_t)u128_hi(z)};
        Residue residue = ((o[3] >> 63) != 0) ? RESIDUE_GT_HALF : RESIDUE_LT_HALF;
        *out = finalize_128_ctxnull(neg, d - 33, coeff, residue, rounding, ctxnull);
        return true;
    }
    return false;
}

// |x| = c 10^q, below 10^5 for sinh and cosh.
static bool hyperbolic_base2Float(int bn, HyperbolicFunction fn, bool neg, u128 c, int q, Round rounding, Context *ctxnull, D128 *out) {
    Base2Float x = pow10_base2Float(bn, of128_base2Float(bn, c), q), one = of_base2Float(bn, 1), v;
    int safe = base2FloatSafeBitCount(bn);
    if ((fn == HYPERBOLIC_FUNCTION_SINH) || (fn == HYPERBOLIC_FUNCTION_COSH) || (fn == HYPERBOLIC_FUNCTION_TANH)) {
        Base2Float e = exp_base2Float(bn, x), i = inv_base2Float(bn, e), sum = add_base2Float(bn, e, i), diff = sub_base2Float(bn, e, i);
        if (fn != HYPERBOLIC_FUNCTION_COSH) { safe -= e.e - diff.e; } // for a small x
        v = (fn == HYPERBOLIC_FUNCTION_TANH) ? div_base2Float(bn, diff, sum) : scale_base2Float((fn == HYPERBOLIC_FUNCTION_SINH) ? diff : sum, -1);
    } else {
        // |x - 1| exactly, for x near 1
        u128 unit = ((q <= 0) && (q >= -34)) ? powerOfTen128(-q) : pack_128_64x64(0, 0);
        Base2Float less = !u128_is0(unit)
                      ? pow10_base2Float(bn, of128_base2Float(bn, u128_lt(unit, c) ? u128_sub(c, unit) : u128_sub(unit, c)), q)
                      : sub_base2Float(bn, x, one);
        less.neg = false;
        if (fn == HYPERBOLIC_FUNCTION_ATANH) {
            v = scale_base2Float(ln_base2Float(bn, div_base2Float(bn, add_base2Float(bn, one, x), less)), -1);
        } else {
            Base2Float sq = (fn == HYPERBOLIC_FUNCTION_ACOSH) ? mul_base2Float(bn, less, add_base2Float(bn, x, one)) : add_base2Float(bn, sqr_base2Float(bn, x), one);
            v = ln_base2Float(bn, add_base2Float(bn, x, sqrt_base2Float(bn, sq)));
        }
        if (v.e < 0) { safe += v.e - 1; } // the logarithm of a value near 1
    }
    v.neg = neg;
    return round_base2Float(bn, v, safe, rounding, ctxnull, out);
}

// sin a, for 0 <= a <= pi/2
static Base2Float sin_base2Float(int bn, Base2Float a) {
    Base2Float q = sqr_base2Float(bn, a), s = of_base2Float(bn, 1);
    for (int n = 12 * bn + 12; n >= 1; n--) { s = sub_base2Float(bn, of_base2Float(bn, 1), divw_base2Float(bn, mul_base2Float(bn, q, s), (uint64_t)(2 * n * (2 * n + 1)))); }
    return mul_base2Float(bn, a, s);
}

// fn of pi g, g = n 10^-k / 2^a in (0, 1/4]: sin pi g, and cos pi g as sin pi (1/2 - g).
static bool trigPi_base2Float(int bn, TrigPiFunction fn, bool neg, u128 n, int k, int a, Round rounding, Context *ctxnull, D128 *out) {
    Base2Float g = scale_base2Float(pow10_base2Float(bn, of128_base2Float(bn, n), -k), -a), pi = load_base2Float(bn, BASE2_FLOAT_PI, 2);
    Base2Float sn = sin_base2Float(bn, mul_base2Float(bn, pi, g)), v = sn;
    if (fn != TRIG_PI_FUNCTION_SIN) {
        Base2Float cs = sin_base2Float(bn, mul_base2Float(bn, pi, sub_base2Float(bn, scale_base2Float(of_base2Float(bn, 1), -1), g)));
        v = (fn == TRIG_PI_FUNCTION_COS) ? cs : (fn == TRIG_PI_FUNCTION_TAN) ? div_base2Float(bn, sn, cs) : div_base2Float(bn, cs, sn);
    }
    v.neg = neg;
    return round_base2Float(bn, v, base2FloatSafeBitCount(bn), rounding, ctxnull, out);
}

// x / pi, plus 1/2 if asked, is k + f. Returns f's distance to the nearest integer, whether k is
// odd, whether f is above 1/2, and 1/2 less that distance. |x| = c 10^q at least 10^-21. The 7
// words beyond bn cover 126 bits that a distance can lose, 70 for a small x, and c's 113.
static Base2Float turns_base2Float(int bn, u128 c, int q, bool plusHalf, bool *odd, bool *above, Base2Float *toHalf) {
    uint64_t w[BASE2_FLOAT_INV_PI_WORDS + 2], cw[2] = {u128_lo(c), u128_hi(c)};
    int n = bn + 7 + ((q > 0) ? q * 10 / 192 + 1 : 0); // log2(10) / 64 is below 10 / 192
    mul_u64Array(w, BASE2_FLOAT_INV_PI + BASE2_FLOAT_INV_PI_WORDS - n, n, cw, 2);
    for (; q < 0; q += 19) {
        int t = (q > -19) ? -q : 19;
        uint64_t r = 0;
        for (int i = n + 1; i >= 0; i--) { w[i] = udiv128_pow10(&r, r, w[i], t); }
        if (q > -19) { break; }
    }
    for (; q > 0; q -= 19) { // only the lowest word of the integer is kept
        uint64_t t = p10lo((q < 19) ? q : 19), carry = 0;
        for (int i = 0; i <= n; i++) {
            u128 v = u128_add64(u128_mul64(w[i], t), carry);
            w[i] = u128_lo(v);
            carry = u128_hi(v);
        }
    }
    if (plusHalf) { w[n] += addCarry64(&w[n - 1], 0, w[n - 1], UINT64_C(1) << 63); }
    *odd = (w[n] & 1) != 0;
    *above = (w[n - 1] >> 63) != 0;
    if (*above) { neg_u64Array(w, n); }
    Base2Float d = norm_base2Float(bn, w, n, 0, false);
    neg_u64Array(w, n);
    w[n - 1] ^= UINT64_C(1) << 63;
    *toHalf = norm_base2Float(bn, w, n, 0, false);
    return d;
}

// sin, cos or tan of x = (-1)^xneg c 10^q: decimal128-c-libbid's trig.
static bool trig_base2Float(int bn, TrigFunction fn, bool xneg, u128 c, int q, Round rounding, Context *ctxnull, D128 *out) {
    bool odd, above;
    Base2Float toHalf, pi = load_base2Float(bn, BASE2_FLOAT_PI, 2), v = sin_base2Float(bn, mul_base2Float(bn, pi, turns_base2Float(bn, c, q, fn == TRIG_FUNCTION_COS, &odd, &above, &toHalf)));
    if (fn == TRIG_FUNCTION_TAN) { v = div_base2Float(bn, v, sin_base2Float(bn, mul_base2Float(bn, pi, toHalf))); }
    v.neg = (fn == TRIG_FUNCTION_SIN) ? (xneg != odd) : (fn == TRIG_FUNCTION_COS) ? odd : (xneg != above);
    return round_base2Float(bn, v, base2FloatSafeBitCount(bn), rounding, ctxnull, out);
}

// atan t, for 0 <= t <= 1: y + atan((t cos y - sin y) / (cos y + t sin y)), y = atan t in double.
// A t below 2^-64 bn is its own arctangent to more than bn words (atan t = t - t^3/3 + ...).
static Base2Float atan_base2Float(int bn, Base2Float t) {
    if (isZero_base2Float(bn, &t) || (t.e < -64 * bn)) { return t; }
    Base2Float y = ofDouble_base2Float(bn, atan(toDouble_base2Float(bn, t)));
    if (!isZero_base2Float(bn, &y)) {
        Base2Float sn = sin_base2Float(bn, y), cs = sin_base2Float(bn, sub_base2Float(bn, load_base2Float(bn, BASE2_FLOAT_PI, 1), y));
        t = div_base2Float(bn, sub_base2Float(bn, mul_base2Float(bn, t, cs), sn), add_base2Float(bn, cs, mul_base2Float(bn, t, sn)));
    }
    if (isZero_base2Float(bn, &t)) { return y; }
    Base2Float q = sqr_base2Float(bn, t), s = of_base2Float(bn, 0); // t is below 2^-45
    for (int n = 64 * bn / (-2 * t.e) + 2; n >= 0; n--) { s = sub_base2Float(bn, divw_base2Float(bn, of_base2Float(bn, 1), (uint64_t)(2 * n + 1)), mul_base2Float(bn, q, s)); }
    return add_base2Float(bn, y, mul_base2Float(bn, t, s));
}

// The angle of the point (xc 10^xq, yc 10^yq), or of (-xc 10^xq, yc 10^yq) if left, in radians, or
// divided by pi if pi. Not both are 0. For asin and acos, where one of them is at most 1 (the
// other's c and q are not used), the other is the root of 1 less its square, which is exact for an
// argument near 1.
static bool angle_base2Float(int bn, ArcFunction fn, bool pi, bool neg, bool left, u128 yc, int yq, u128 xc, int xq, Round rounding,
                     Context *ctxnull, D128 *out) {
    Base2Float y = pow10_base2Float(bn, of128_base2Float(bn, yc), yq), x = pow10_base2Float(bn, of128_base2Float(bn, xc), xq), one = of_base2Float(bn, 1);
    if (fn != ARC_FUNCTION_ATAN2) {
        Base2Float a = (fn == ARC_FUNCTION_ASIN) ? y : x;
        u128 c = (fn == ARC_FUNCTION_ASIN) ? yc : xc;
        int q = (fn == ARC_FUNCTION_ASIN) ? yq : xq;
        Base2Float less = sub_base2Float(bn, one, a);
        if ((q <= 0) && (q >= -34)) { less = pow10_base2Float(bn, of128_base2Float(bn, u128_sub(powerOfTen128(-q), c)), q); } // exact, near 1
        Base2Float root = sqrt_base2Float(bn, mul_base2Float(bn, less, add_base2Float(bn, one, a)));
        if (fn == ARC_FUNCTION_ASIN) {
            x = root;
        } else {
            y = root;
        }
    }
    Base2Float d = sub_base2Float(bn, x, y), v, half = load_base2Float(bn, BASE2_FLOAT_PI, 1);
    if (d.neg) {
        v = sub_base2Float(bn, half, atan_base2Float(bn, div_base2Float(bn, x, y)));
    } else {
        v = atan_base2Float(bn, div_base2Float(bn, y, x));
    }
    if (left) { v = sub_base2Float(bn, load_base2Float(bn, BASE2_FLOAT_PI, 2), v); }
    if (pi) { v = div_base2Float(bn, v, load_base2Float(bn, BASE2_FLOAT_PI, 2)); }
    v.neg = neg;
    return round_base2Float(bn, v, base2FloatSafeBitCount(bn), rounding, ctxnull, out);
}

D128 base2FloatHyperbolic(HyperbolicFunction fn, bool neg, u128 c, int q, Round rounding, Context *ctxnull) {
    D128 r;
    if (hyperbolic_base2Float(6, fn, neg, c, q, rounding, ctxnull, &r)) { return r; }
    if (hyperbolic_base2Float(12, fn, neg, c, q, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

D128 base2FloatTrigPi(TrigPiFunction fn, bool neg, u128 n, int k, int a, Round rounding, Context *ctxnull) {
    D128 r;
    if (trigPi_base2Float(6, fn, neg, n, k, a, rounding, ctxnull, &r)) { return r; }
    if (trigPi_base2Float(12, fn, neg, n, k, a, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

D128 base2FloatTrig(TrigFunction fn, bool xneg, u128 c, int q, Round rounding, Context *ctxnull) {
    D128 r;
    if (trig_base2Float(6, fn, xneg, c, q, rounding, ctxnull, &r)) { return r; }
    if (trig_base2Float(12, fn, xneg, c, q, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

D128 base2FloatAngle(ArcFunction fn, bool pi, bool neg, bool left, u128 yc, int yq, u128 xc, int xq, Round rounding,
                        Context *ctxnull) {
    D128 r;
    if (angle_base2Float(6, fn, pi, neg, left, yc, yq, xc, xq, rounding, ctxnull, &r)) { return r; }
    if (angle_base2Float(12, fn, pi, neg, left, yc, yq, xc, xq, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

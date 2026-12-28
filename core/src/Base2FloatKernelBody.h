// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// The base-2 float kernel in Base2Float (Base2FloatBody.h): simple and slow, for what the
// fixed-point paths do not decide. Included by Base2FloatKernel.c once for each width (384 and 768),
// after Base2FloatBody.h. Ported from decimal128-c-libbid 648b420
// (src/bid_wide_impl.h): exp, ln, the rounding test, the hyperbolic functions, its trig functions
// and its inverse trig functions (angle), to which the half-revolution forms are added.
// Each operation is right to a few last bits; BASE2_FLOAT_SAFE_BIT_COUNT leaves 80 bits for all of them.

#define BASE2_FLOAT_SAFE_BIT_COUNT (64 * BN - 80)

static Base2Float W(exp)(Base2Float a) { // |a| below 2^20
    if (W(isZero)(&a) || (a.e < -64 * BN)) { return W(add)(W(of)(1), a); }
    int k = (int)floor(W(toDouble)((a.e < -900) ? W(of)(0) : a) * 1.4426950408889634 + 0.5);
    Base2Float r = W(sub)(a, W(scale)(W(mulw)(W(load)(BASE2_FLOAT_LN2, 0), (uint64_t)((k < 0) ? -k : k)), 0));
    if (k < 0) { r = W(add)(a, W(mulw)(W(load)(BASE2_FLOAT_LN2, 0), (uint64_t)-k)); }
    r.e -= 12;
    Base2Float s = W(of)(1);
    for (int n = 64 * BN / 12; n >= 1; n--) { s = W(add)(W(of)(1), W(divw)(W(mul)(s, r), (uint64_t)n)); }
    for (int i = 0; i < 12; i++) { s = W(sqr)(s); }
    return W(scale)(s, k);
}

static Base2Float W(ln)(Base2Float a) { // a > 0
    int k = a.e;
    a.e = 0;
    if (W(toDouble)(a) < 0.7) {
        a.e = 1;
        k--;
    }
    Base2Float y = W(ofDouble)(log(W(toDouble)(a)));
    Base2Float t = W(sub)(W(mul)(a, W(exp)(W(negate)(y))), W(of)(1)), s = W(of)(0);
    if (!W(isZero)(&t)) {
        for (int n = 64 * BN / -t.e + 2; n >= 1; n--) { s = W(sub)(W(divw)(W(of)(1), (uint64_t)n), W(mul)(t, s)); }
        s = W(mul)(s, t);
    }
    Base2Float l = W(mulw)(W(load)(BASE2_FLOAT_LN2, 0), (uint64_t)((k < 0) ? -k : k));
    l.neg = k < 0;
    // Near 1, where they would cancel, k is 0.
    return W(add)(l, W(add)(y, s));
}

// Rounds v, whose error is below 2^(v.e - safe). False when undecided; 12 words take the result
// as it is.
static bool W(round)(Base2Float v, int safe, Round rounding, Context *ctxnull, D128 *out) {
    if (W(isZero)(&v) || ((safe < 130) && (BN != 12))) { return false; }
    bool neg = v.neg;
    v.neg = false;
    int d = (int)floor(((double)v.e - 1) * 0.30102999566398120);
    for (int tries = 0; tries < 4; tries++) {
        Base2Float y = W(pow10)(v, 33 - d);
        if ((y.e < 100) || (y.e > 127)) { return false; } // y is near 10^33 to 10^34
        uint64_t o[BN + 2], a[BN + 2] = {0};
        for (int i = 0; i < BN; i++) { a[i] = y.w[i]; }
        // the value is a / 2^(64 BN - y.e): the integer, and the 256 bits below it
        shr_u64Array(o, 6, a, BN, (64 * BN - y.e - 256 < 0) ? 0 : 64 * BN - y.e - 256);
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
        if (((window < 8) || (all0 == 0) || (all1 == ones)) && (BN != 12)) { return false; }
        U128 coeff = {.dw0 = (int64_t)u128_lo(z), .dw1 = (int64_t)u128_hi(z)};
        Residue residue = ((o[3] >> 63) != 0) ? RESIDUE_GT_HALF : RESIDUE_LT_HALF;
        *out = finalize_128_ctxnull(neg, d - 33, coeff, residue, rounding, ctxnull);
        return true;
    }
    return false;
}

// |x| = c 10^q, below 10^5 for sinh and cosh.
static bool W(hyperbolic)(HyperbolicFunction fn, bool neg, u128 c, int q, Round rounding, Context *ctxnull, D128 *out) {
    Base2Float x = W(pow10)(W(of128)(c), q), one = W(of)(1), v;
    int safe = BASE2_FLOAT_SAFE_BIT_COUNT;
    if ((fn == HYPERBOLIC_FUNCTION_SINH) || (fn == HYPERBOLIC_FUNCTION_COSH) || (fn == HYPERBOLIC_FUNCTION_TANH)) {
        Base2Float e = W(exp)(x), i = W(inv)(e), sum = W(add)(e, i), diff = W(sub)(e, i);
        if (fn != HYPERBOLIC_FUNCTION_COSH) { safe -= e.e - diff.e; } // for a small x
        v = (fn == HYPERBOLIC_FUNCTION_TANH) ? W(div)(diff, sum) : W(scale)((fn == HYPERBOLIC_FUNCTION_SINH) ? diff : sum, -1);
    } else {
        // |x - 1| exactly, for x near 1
        u128 unit = ((q <= 0) && (q >= -34)) ? powerOfTen128(-q) : pack_128_64x64(0, 0);
        Base2Float less = !u128_is0(unit)
                      ? W(pow10)(W(of128)(u128_lt(unit, c) ? u128_sub(c, unit) : u128_sub(unit, c)), q)
                      : W(sub)(x, one);
        less.neg = false;
        if (fn == HYPERBOLIC_FUNCTION_ATANH) {
            v = W(scale)(W(ln)(W(div)(W(add)(one, x), less)), -1);
        } else {
            Base2Float sq = (fn == HYPERBOLIC_FUNCTION_ACOSH) ? W(mul)(less, W(add)(x, one)) : W(add)(W(sqr)(x), one);
            v = W(ln)(W(add)(x, W(sqrt)(sq)));
        }
        if (v.e < 0) { safe += v.e - 1; } // the logarithm of a value near 1
    }
    v.neg = neg;
    return W(round)(v, safe, rounding, ctxnull, out);
}

// sin a, for 0 <= a <= pi/2
static Base2Float W(sin)(Base2Float a) {
    Base2Float q = W(sqr)(a), s = W(of)(1);
    for (int n = 12 * BN + 12; n >= 1; n--) { s = W(sub)(W(of)(1), W(divw)(W(mul)(q, s), (uint64_t)(2 * n * (2 * n + 1)))); }
    return W(mul)(a, s);
}

// fn of pi g, g = n 10^-k / 2^a in (0, 1/4]: sin pi g, and cos pi g as sin pi (1/2 - g).
static bool W(trigPi)(TrigPiFunction fn, bool neg, u128 n, int k, int a, Round rounding, Context *ctxnull, D128 *out) {
    Base2Float g = W(scale)(W(pow10)(W(of128)(n), -k), -a), pi = W(load)(BASE2_FLOAT_PI, 2);
    Base2Float sn = W(sin)(W(mul)(pi, g)), v = sn;
    if (fn != TRIG_PI_FUNCTION_SIN) {
        Base2Float cs = W(sin)(W(mul)(pi, W(sub)(W(scale)(W(of)(1), -1), g)));
        v = (fn == TRIG_PI_FUNCTION_COS) ? cs : (fn == TRIG_PI_FUNCTION_TAN) ? W(div)(sn, cs) : W(div)(cs, sn);
    }
    v.neg = neg;
    return W(round)(v, BASE2_FLOAT_SAFE_BIT_COUNT, rounding, ctxnull, out);
}

// x / pi, plus 1/2 if asked, is k + f. Returns f's distance to the nearest integer, whether k is
// odd, whether f is above 1/2, and 1/2 less that distance. |x| = c 10^q at least 10^-21. The 7
// words beyond BN cover 126 bits that a distance can lose, 70 for a small x, and c's 113.
static Base2Float W(turns)(u128 c, int q, bool plusHalf, bool *odd, bool *above, Base2Float *toHalf) {
    uint64_t w[BASE2_FLOAT_INV_PI_WORDS + 2], cw[2] = {u128_lo(c), u128_hi(c)};
    int n = BN + 7 + ((q > 0) ? q * 10 / 192 + 1 : 0); // log2(10) / 64 is below 10 / 192
    mul_u64Array(w, BASE2_FLOAT_INV_PI + BASE2_FLOAT_INV_PI_WORDS - n, n, cw, 2);
    for (; q < 0; q += 19) {
        int t = (q > -19) ? -q : 19;
        uint64_t r = 0;
        for (int i = n + 1; i >= 0; i--) { w[i] = udiv128_pow10(r, w[i], t, &r); }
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
    if (plusHalf) { w[n] += addCarry64(0, w[n - 1], UINT64_C(1) << 63, &w[n - 1]); }
    *odd = (w[n] & 1) != 0;
    *above = (w[n - 1] >> 63) != 0;
    if (*above) { neg_u64Array(w, n); }
    Base2Float d = W(norm)(w, n, 0, false);
    neg_u64Array(w, n);
    w[n - 1] ^= UINT64_C(1) << 63;
    *toHalf = W(norm)(w, n, 0, false);
    return d;
}

// sin, cos or tan of x = (-1)^xneg c 10^q: decimal128-c-libbid's trig.
static bool W(trig)(TrigFunction fn, bool xneg, u128 c, int q, Round rounding, Context *ctxnull, D128 *out) {
    bool odd, above;
    Base2Float toHalf, pi = W(load)(BASE2_FLOAT_PI, 2), v = W(sin)(W(mul)(pi, W(turns)(c, q, fn == TRIG_FUNCTION_COS, &odd, &above, &toHalf)));
    if (fn == TRIG_FUNCTION_TAN) { v = W(div)(v, W(sin)(W(mul)(pi, toHalf))); }
    v.neg = (fn == TRIG_FUNCTION_SIN) ? (xneg != odd) : (fn == TRIG_FUNCTION_COS) ? odd : (xneg != above);
    return W(round)(v, BASE2_FLOAT_SAFE_BIT_COUNT, rounding, ctxnull, out);
}

// atan t, for 0 <= t <= 1: y + atan((t cos y - sin y) / (cos y + t sin y)), y = atan t in double.
// A t below 2^-64 BN is its own arctangent to more than BN words (atan t = t - t^3/3 + ...).
static Base2Float W(atan)(Base2Float t) {
    if (W(isZero)(&t) || (t.e < -64 * BN)) { return t; }
    Base2Float y = W(ofDouble)(atan(W(toDouble)(t)));
    if (!W(isZero)(&y)) {
        Base2Float sn = W(sin)(y), cs = W(sin)(W(sub)(W(load)(BASE2_FLOAT_PI, 1), y));
        t = W(div)(W(sub)(W(mul)(t, cs), sn), W(add)(cs, W(mul)(t, sn)));
    }
    if (W(isZero)(&t)) { return y; }
    Base2Float q = W(sqr)(t), s = W(of)(0); // t is below 2^-45
    for (int n = 64 * BN / (-2 * t.e) + 2; n >= 0; n--) { s = W(sub)(W(divw)(W(of)(1), (uint64_t)(2 * n + 1)), W(mul)(q, s)); }
    return W(add)(y, W(mul)(t, s));
}

// The angle of the point (xc 10^xq, yc 10^yq), or of (-xc 10^xq, yc 10^yq) if left, in radians, or
// divided by pi if pi. Not both are 0. For asin and acos, where one of them is at most 1 (the
// other's c and q are not used), the other is the root of 1 less its square, which is exact for an
// argument near 1.
static bool W(angle)(ArcFunction fn, bool pi, bool neg, bool left, u128 yc, int yq, u128 xc, int xq, Round rounding,
                     Context *ctxnull, D128 *out) {
    Base2Float y = W(pow10)(W(of128)(yc), yq), x = W(pow10)(W(of128)(xc), xq), one = W(of)(1);
    if (fn != ARC_FUNCTION_ATAN2) {
        Base2Float a = (fn == ARC_FUNCTION_ASIN) ? y : x;
        u128 c = (fn == ARC_FUNCTION_ASIN) ? yc : xc;
        int q = (fn == ARC_FUNCTION_ASIN) ? yq : xq;
        Base2Float less = W(sub)(one, a);
        if ((q <= 0) && (q >= -34)) { less = W(pow10)(W(of128)(u128_sub(powerOfTen128(-q), c)), q); } // exact, near 1
        Base2Float root = W(sqrt)(W(mul)(less, W(add)(one, a)));
        if (fn == ARC_FUNCTION_ASIN) {
            x = root;
        } else {
            y = root;
        }
    }
    Base2Float d = W(sub)(x, y), v, half = W(load)(BASE2_FLOAT_PI, 1);
    if (d.neg) {
        v = W(sub)(half, W(atan)(W(div)(x, y)));
    } else {
        v = W(atan)(W(div)(y, x));
    }
    if (left) { v = W(sub)(W(load)(BASE2_FLOAT_PI, 2), v); }
    if (pi) { v = W(div)(v, W(load)(BASE2_FLOAT_PI, 2)); }
    v.neg = neg;
    return W(round)(v, BASE2_FLOAT_SAFE_BIT_COUNT, rounding, ctxnull, out);
}

#undef Base2Float
#undef BASE2_FLOAT_TYPE
#undef BASE2_FLOAT_TYPE2
#undef W
#undef BASE2_FLOAT_CAT
#undef BASE2_FLOAT_CAT2
#undef BASE2_FLOAT_SAFE_BIT_COUNT

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128InverseTrig.h"

#include <stddef.h> // NULL

#include "CalcBitLenDigitLen.h"   // digitLen_u128
#include "D128LogBScaleB.h"       // d128_fromInt64QExp_ctxnull
#include "Finalize.h"             // finalize_128_ctxnull
#include "FixedPointElementary.h" // fixedNudge
#include "FixedPointExpLog.h"     // u128, powerOfTen128
#include "FixedPointTrig.h"       // fixedPointAngle, fixedPointArcSinCos
#include "FixedPointTrigTables.h" // TRIG_DEC_*
#include "InvalidCause.h"
#include "Residue.h"
#include "Round05Up.h"
#include "Base2FloatKernel.h" // base2FloatAngle

// asin, acos, atan, atan2 and their half-revolution forms, after decimal128-c-libbid 648b420
// (src/bid128_trig.c, arc, atan, atan2) for the special values and the tiny arguments, with the
// half-revolution forms added: the angle of a point, in fixed point (FixedPointTrig.c) or, when its
// error bound does not decide the rounding, in the base-2 float kernel (Base2FloatKernel.c).
// Tiny arguments: asin x = x + x^3/6 + ... is x nudged away from zero, atan x = x - x^3/3 + ...
// toward it; a tiny y/x makes atan2 a nudge of y/x, of pi or of pi/2.

// v times 10^q, an exact result: 1/4, 1/2, 3/4 or 1 (25, -2; 5, -1; 75, -2; 1, 0).
static D128 arcExact(bool neg, int64_t v, int q, Context *ctxnull) { return d128_fromInt64QExp_ctxnull(neg ? -v : v, q, ctxnull); }

// A constant c 10^q given by its first 34 digits and whether the rest is above a half: nudged
// (by less than a tenth of a unit) by a term too small to cross a half, rounded.
static D128 arcConstant(bool neg, u128 c, int q, bool aboveHalf, Round rounding, Context *ctxnull) {
    if (aboveHalf) { return fixedNudge(neg, u128_add64(c, 1), q, false, rounding, ctxnull); }
    return fixedNudge(neg, c, q, true, rounding, ctxnull);
}

static D128 arcHalfPi(bool neg, Round rounding, Context *ctxnull) {
    return arcConstant(neg, TRIG_DEC_PI_OVER_2_C, -33, TRIG_DEC_PI_OVER_2_ABOVE_HALF, rounding, ctxnull);
}

static D128 arcFullPi(bool neg, Round rounding, Context *ctxnull) {
    return arcConstant(neg, TRIG_DEC_PI_C, -33, TRIG_DEC_PI_ABOVE_HALF, rounding, ctxnull);
}

// y/x = yc 10^yq / (xc 10^xq) as z 10^e, z of 36 digits (35 if it is 10^35 less 1) and the
// remainder: true when the quotient is exact. Long division, digit by digit.
static bool arcQuotient(u128 *zOut, int *eOut, u128 yc, int yq, u128 xc, int xq) {
    unsigned digits[34];
    int ny = 0;
    for (u128 t = yc; !u128_is0(t); ny++) {
        uint64_t r;
        u128 q = divPow10_q128r64_128(&r, t, 1);
        digits[ny] = (unsigned)r;
        t = q;
    }
    u128 z = pack_128_64x64(0, 0), r = pack_128_64x64(0, 0), limit = powerOfTen128(35);
    int e = yq - xq;
    for (int i = ny - 1;; i--) {
        unsigned d = 0;
        if (i >= 0) {
            d = digits[i];
        } else if (!u128_lt(z, limit)) {
            break;
        } else {
            e--;
        }
        r = u128_add64(u128_add(u128_shl(r, 3), u128_shl(r, 1)), d); // below 10 xc, under 2^117
        unsigned qd = 0;
        while (!u128_lt(r, xc)) {
            r = u128_sub(r, xc);
            qd++;
        }
        z = u128_add64(u128_add(u128_shl(z, 3), u128_shl(z, 1)), qd);
    }
    *zOut = z;
    *eOut = e;
    return u128_is0(r);
}

// z 10^e, a little more (when !exact: z is y/x cut short) or a little less (exact: z less 1 and
// above a half), rounded.
static D128 arcQuotientRounded(bool neg, u128 z, int e, bool exactQ, Round rounding, Context *ctxnull) {
    if (exactQ) { z = u128_sub(z, pack_128_64x64(0, 1)); }
    U128 coeff = {.dw0 = (int64_t)u128_lo(z), .dw1 = (int64_t)u128_hi(z)};
    return finalize_128_ctxnull(neg, e, coeff, exactQ ? RESIDUE_GT_HALF : RESIDUE_LT_HALF, rounding, ctxnull);
}

// The angle of the point ((-1)^left xc 10^xq, yc 10^yq), both nonzero and finite, with the sign
// neg, in radians or, if pi, in half-revolutions; not an exact result.
static D128 inverseTrigImpl(bool pi, bool neg, bool left, u128 yc, int yq, u128 xc, int xq, Round rounding, Context *ctxnull) {
    int ny = digitLen_u128(u128_lo(yc), u128_hi(yc)), nx = digitLen_u128(u128_lo(xc), u128_hi(xc));
    int delta = (yq + ny) - (xq + nx); // y/x in (10^(delta - 1), 10^(delta + 1))
    D128 r;
    if (delta >= 40) { // pi/2 less (or, left, more) x/y, below 10^-39
        if (pi) { return fixedNudge(neg, pack_128_64x64(0, 5), -1, left, rounding, ctxnull); }
        return arcHalfPi(neg, rounding, ctxnull);
    }
    if (delta <= -40) { // y/x below 10^-39
        if (left) { // pi less it
            if (pi) { return fixedNudge(neg, pack_128_64x64(0, 1), 0, false, rounding, ctxnull); }
            return arcFullPi(neg, rounding, ctxnull);
        }
        if (!pi) { // y/x less a relative 10^-78 at most: 36 digits leave it on the same side of each half
            u128 z;
            int e;
            bool exactQ = arcQuotient(&z, &e, yc, yq, xc, xq);
            return arcQuotientRounded(neg, z, e, exactQ, rounding, ctxnull);
        }
        // (y/x)/pi, its series' second term below 10^-78 of the first: y/x moved to 10^-40, and the
        // power of ten after
        int q = -40 - ny + nx, e10 = (yq - xq) - q;
        if (fixedPointAngle(&r, true, neg, false, yc, xc, q, e10, rounding, ctxnull)) { return r; }
        return base2FloatAngle(ARC_FUNCTION_ATAN2, true, neg, false, yc, yq, xc, xq, rounding, ctxnull);
    }
    if (fixedPointAngle(&r, pi, neg, left, yc, xc, yq - xq, 0, rounding, ctxnull)) { return r; }
    if (!pi && !left && (delta <= -3) && fixedPointArcNearZero(&r, false, neg, yc, xc, yq - xq, rounding, ctxnull)) {
        return r;
    }
    if (!pi && !left && (delta <= -19)) {
        // A y/x below 10^-18 that is exact in 36 digits leaves atan(y/x) = y/x (1 - (y/x)^2/3 + ...)
        // too near it for the fixed-point bound; it is y/x nudged down.
        u128 z;
        int e;
        if (arcQuotient(&z, &e, yc, yq, xc, xq)) { return arcQuotientRounded(neg, z, e, true, rounding, ctxnull); }
    }
    return base2FloatAngle(ARC_FUNCTION_ATAN2, pi, neg, left, yc, yq, xc, xq, rounding, ctxnull);
}

// atan or atanPi
static D128 arcTangent(bool pi, D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, arcTangent(pi, x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = arcTangent(pi, x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isNaN(x)) { return ctxNanOperand1_ctxnull(ctxnull, x); }
    bool neg = d128_signFlag(x);
    if (d128_isInfinite(x)) { return pi ? arcExact(neg, 5, -1, ctxnull) : arcHalfPi(neg, rounding, ctxnull); } // 9.2.1
    if (d128_isZero(x)) { return d128_zero(neg, 0); }
    U128 cx = d128_u128(x);
    u128 c = pack_128_64x64((uint64_t)cx.dw1, (uint64_t)cx.dw0);
    int q = d128_qExp(x), n = digitLen_u128((uint64_t)cx.dw0, (uint64_t)cx.dw1);
    if (pi && (q + n == 1) && (q <= 0) && !u128_lt(c, powerOfTen128(n - 1)) && !u128_lt(powerOfTen128(n - 1), c)) {
        return arcExact(neg, 25, -2, ctxnull); // atanPi(+-1)
    }
    if (!pi && (q + n <= -20)) { return fixedNudge(neg, c, q, false, rounding, ctxnull); } // x - x^3/3
    return inverseTrigImpl(pi, neg, false, c, q, pack_128_64x64(0, 1), 0, rounding, ctxnull);
}

// asin, acos or their half-revolution forms
static D128 arcSineCosine(bool acos, bool pi, D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, arcSineCosine(acos, pi, x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = arcSineCosine(acos, pi, x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isNaN(x)) { return ctxNanOperand1_ctxnull(ctxnull, x); }
    if (d128_isInfinite(x)) { return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_OUTSIDE_DOMAIN, D128_QNAN0); }
    bool neg = d128_signFlag(x);
    if (d128_isZero(x)) {
        if (!acos) { return d128_zero(neg, 0); }
        return pi ? arcExact(false, 5, -1, ctxnull) : arcHalfPi(false, rounding, ctxnull);
    }
    U128 cx = d128_u128(x);
    u128 c = pack_128_64x64((uint64_t)cx.dw1, (uint64_t)cx.dw0);
    int q = d128_qExp(x), n = digitLen_u128((uint64_t)cx.dw0, (uint64_t)cx.dw1), sci = q + n;
    if (sci >= 1) { // |x| at least 1
        if ((sci > 1) || (q > 0) || u128_lt(powerOfTen128(n - 1), c)) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_OUTSIDE_DOMAIN, D128_QNAN0);
        }
        if (!acos) { return pi ? arcExact(neg, 5, -1, ctxnull) : arcHalfPi(neg, rounding, ctxnull); } // +-1
        if (!neg) { return d128_zero(false, 0); }                                              // 9.2.1
        return pi ? arcExact(false, 1, 0, ctxnull) : arcFullPi(false, rounding, ctxnull);
    }
    if (acos) {
        if (sci <= -36) { // pi/2 less x, x below a thousandth of a unit of pi/2's last digit
            if (pi) { return fixedNudge(false, pack_128_64x64(0, 5), -1, neg, rounding, ctxnull); }
            return arcHalfPi(false, rounding, ctxnull);
        }
    } else if (!pi && (sci <= -20)) {
        return fixedNudge(neg, c, q, true, rounding, ctxnull); // x + x^3/6
    } else if (pi && (sci <= -40)) { // x / pi: as atanPi, the terms in x^3 below 10^-78 of it
        int qs = -40 - n, e10 = q - qs;
        D128 r;
        if (fixedPointAngle(&r, true, neg, false, c, pack_128_64x64(0, 1), qs, e10, rounding, ctxnull)) { return r; }
        return base2FloatAngle(ARC_FUNCTION_ASIN, true, neg, false, c, q, pack_128_64x64(0, 0), 0, rounding, ctxnull);
    }
    D128 r;
    if (fixedPointArcSinCos(&r, acos, pi, neg, c, q, rounding, ctxnull)) { return r; }
    if (!acos && !pi && (sci <= -3) && fixedPointArcNearZero(&r, true, neg, c, pack_128_64x64(0, 1), q, rounding, ctxnull)) {
        return r;
    }
    if (acos) { return base2FloatAngle(ARC_FUNCTION_ACOS, pi, false, neg, pack_128_64x64(0, 0), 0, c, q, rounding, ctxnull); }
    return base2FloatAngle(ARC_FUNCTION_ASIN, pi, neg, false, c, q, pack_128_64x64(0, 0), 0, rounding, ctxnull);
}

// c 10^k, below 10^34
static u128 scaleTen(u128 c, int k) {
    for (; k > 0; k -= 19) {
        uint64_t t = p10lo((k < 19) ? k : 19);
        c = u128_add(u128_mul64(u128_lo(c), t), pack_128_64x64(u128_hi(c) * t, 0));
    }
    return c;
}

// atan2 or atan2Pi of (y, x)
static D128 arcTangent2(bool pi, D128 y, D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY2(y, x, arcTangent2(pi, y, x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = arcTangent2(pi, y, x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isNaN(y) || d128_isNaN(x)) { return ctxNanOperand2_ctxnull(ctxnull, y, x); }
    bool neg = d128_signFlag(y), left = d128_signFlag(x);
    bool yinf = d128_isInfinite(y), xinf = d128_isInfinite(x), yzero = !yinf && d128_isZero(y), xzero = !xinf && d128_isZero(x);
    // 9.2.1's special cases: constants, inexact unless 0 in radians, exact in half-revolutions
    if (yzero) {
        if (!left) { return d128_zero(neg, 0); }
        return pi ? arcExact(neg, 1, 0, ctxnull) : arcFullPi(neg, rounding, ctxnull);
    }
    if (yinf) {
        if (xinf) {
            if (pi) { return arcExact(neg, left ? 75 : 25, -2, ctxnull); }
            if (left) { return arcConstant(neg, TRIG_DEC_3PI_OVER_4_C, -33, TRIG_DEC_3PI_OVER_4_ABOVE_HALF, rounding, ctxnull); }
            return arcConstant(neg, TRIG_DEC_PI_OVER_4_C, -34, TRIG_DEC_PI_OVER_4_ABOVE_HALF, rounding, ctxnull);
        }
        return pi ? arcExact(neg, 5, -1, ctxnull) : arcHalfPi(neg, rounding, ctxnull);
    }
    if (xinf) {
        if (!left) { return d128_zero(neg, 0); }
        return pi ? arcExact(neg, 1, 0, ctxnull) : arcFullPi(neg, rounding, ctxnull);
    }
    if (xzero) { return pi ? arcExact(neg, 5, -1, ctxnull) : arcHalfPi(neg, rounding, ctxnull); }
    U128 cy = d128_u128(y), cx = d128_u128(x);
    u128 yc = pack_128_64x64((uint64_t)cy.dw1, (uint64_t)cy.dw0), xc = pack_128_64x64((uint64_t)cx.dw1, (uint64_t)cx.dw0);
    int yq = d128_qExp(y), xq = d128_qExp(x);
    if (pi) { // |y| = |x|: +-1/4 or +-3/4
        int ny = digitLen_u128(u128_lo(yc), u128_hi(yc)), nx = digitLen_u128(u128_lo(xc), u128_hi(xc));
        if (yq + ny == xq + nx) {
            // aligned: the one with the larger exponent times 10^(the difference), below 10^34
            int k = yq - xq;
            u128 a = (k > 0) ? scaleTen(yc, k) : yc, b = (k < 0) ? scaleTen(xc, -k) : xc;
            if (!u128_lt(a, b) && !u128_lt(b, a)) { return arcExact(neg, left ? 75 : 25, -2, ctxnull); }
        }
    }
    return inverseTrigImpl(pi, neg, left, yc, yq, xc, xq, rounding, ctxnull);
}

#define ONE_OPERAND_ENTRIES(name, CALL)                                                                      \
    D128 d128_##name##_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) { return CALL(x, rounding, ctxnull); } \
    D128 d128_##name##_tte(D128 x) { return CALL(x, ROUND_TIES_TO_EVEN, NULL); }                             \
    D128 d128_##name##_rnd(D128 x, Round rnd) { return CALL(x, rnd, NULL); }                                 \
    D128 d128_##name##_ctx(D128 x, Context *ctx) { return CALL(x, ctx->round, ctx); }

#define TWO_OPERAND_ENTRIES(name, PI)                                                                        \
    D128 d128_##name##_rnd_ctxnull(D128 y, D128 x, Round rounding, Context *ctxnull) {                        \
        return arcTangent2(PI, y, x, rounding, ctxnull);                                                     \
    }                                                                                                        \
    D128 d128_##name##_tte(D128 y, D128 x) { return arcTangent2(PI, y, x, ROUND_TIES_TO_EVEN, NULL); }        \
    D128 d128_##name##_rnd(D128 y, D128 x, Round rnd) { return arcTangent2(PI, y, x, rnd, NULL); }            \
    D128 d128_##name##_ctx(D128 y, D128 x, Context *ctx) { return arcTangent2(PI, y, x, ctx->round, ctx); }

#define ASIN(x, r, c) arcSineCosine(false, false, x, r, c)
#define ACOS(x, r, c) arcSineCosine(true, false, x, r, c)
#define ATAN(x, r, c) arcTangent(false, x, r, c)
#define ASIN_PI(x, r, c) arcSineCosine(false, true, x, r, c)
#define ACOS_PI(x, r, c) arcSineCosine(true, true, x, r, c)
#define ATAN_PI(x, r, c) arcTangent(true, x, r, c)

ONE_OPERAND_ENTRIES(asin, ASIN)
ONE_OPERAND_ENTRIES(acos, ACOS)
ONE_OPERAND_ENTRIES(atan, ATAN)
ONE_OPERAND_ENTRIES(asinPi, ASIN_PI)
ONE_OPERAND_ENTRIES(acosPi, ACOS_PI)
ONE_OPERAND_ENTRIES(atanPi, ATAN_PI)
TWO_OPERAND_ENTRIES(atan2, false)
TWO_OPERAND_ENTRIES(atan2Pi, true)

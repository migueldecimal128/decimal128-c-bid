// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Pow.h"

#include <stddef.h> // NULL
#include <stdint.h> // INT32_MIN, INT32_MAX

#include "CalcBitLenDigitLen.h"     // d128_digitLen
#include "D128ArithCompare.h"       // cmpMagFnzFnz
#include "D128Pown.h"               // d128_pown_rnd_ctxnull, d128_oneWithQExp
#include "D128PowFixedPoint.h"      // d128_powFixedPoint
#include "D128ToIntegral.h"         // d128_toInt64TowardZero_ctxnull
#include "DivPow10.h"               // div_128_pow10_q128res, Quot128Residue
#include "InvalidCause.h"
#include "MultiPrecisionElementary.h" // multiPrecisionPow128
#include "Round05Up.h"

static const D128 D128_POW_ONE = D128_INIT_FINITE(0, 0, 1);

// Ported from the Swift reference (D128Pow.swift). Integer exponents in int32
// delegate to d128_pown; a larger integer y keeps x's sign iff y is odd
// (powHugeIntegerY). A finite non-zero x^y takes the fixed-point path first
// (D128PowFixedPoint.c), which decides nearly every inexact result; the rest, and the
// exact results, are computed in multiple precision to as many digits as the rounding
// needs (MultiPrecisionElementary.c, Go's math/decimal method) and rounded once:
// correctly rounded in every rounding direction. An exact result takes the GDAS
// preferred exponent floor(y*Q(x)), an inexact one keeps all 34 digits (IEEE 754-2019
// §5.2).

// MARK: special classes (non-integer y)

static D128 powHugeIntegerY(D128 x, D128 y, Round rounding, Context *ctxnull);
static D128 powZerFnz(D128 y, Context *ctxnull);
static D128 powInfFnz(D128 y);
static D128 powFnzInf(D128 x, D128 y);
static D128 powFnzFnz(D128 x, D128 y, Round rounding, Context *ctxnull);
static bool d128_isOddIntegral(D128 x);

D128 d128_pow_tte(D128 x, D128 y) { return d128_pow_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, NULL); }

D128 d128_pow_rnd(D128 x, D128 y, Round rnd) { return d128_pow_rnd_ctxnull(x, y, rnd, NULL); }

D128 d128_pow_ctx(D128 x, D128 y, Context *ctx) { return d128_pow_rnd_ctxnull(x, y, ctx->round, ctx); }

D128 d128_pow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY2(x, y, d128_pow_rnd_ctxnull(x, y, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_pow_rnd_ctxnull(x, y, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    // Integer exponent -> pown. Covers y = 0 (-> 1 for any x), every integer
    // power, and zero/inf/nan bases with integer y (pown owns those classes).
    if (d128_isExactIntegral(y)) {
        int64_t n = d128_toInt64TowardZero_ctxnull(y, NULL);
        if (n > (int64_t)INT32_MIN && n <= (int64_t)INT32_MAX) {
            return d128_pown_rnd_ctxnull(x, (int)n, rounding, ctxnull);
        }
        return powHugeIntegerY(x, y, rounding, ctxnull);
    }

    // NaN operands (y is not an exact integer here).
    if (d128_isNaN(x) || d128_isNaN(y)) {
        // pow(1, qNaN) = 1 with no exception (IEEE 754-2019 §9.2).
        if (d128_isFiniteNonzero(x) && !d128_signFlag(x) && d128_isQuietNaN(y) &&
            cmpMagFnzFnz(x, D128_POW_ONE) == 0) {
            return d128_fromInt64(1);
        }
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }

    // x, y finite or infinite; y is non-integer (so y may be inf).
    if (d128_isZero(x)) {
        if (d128_isInfinite(y)) {
            // pow(+-0, +-inf): y > 0 -> +0, y < 0 -> +inf (no divideByZero).
            return (d128_signFlag(y)) ? D128_POS_INFINITY : d128_zero(false, 0);
        }
        return powZerFnz(y, ctxnull);
    }
    if (d128_isInfinite(x)) {
        if (d128_isInfinite(y)) { return powFnzInf(x, y); }
        return powInfFnz(y);
    }
    if (d128_isInfinite(y)) {
        return powFnzInf(x, y);
    }
    return powFnzFnz(x, y, rounding, ctxnull);
}

// pow(x, y) for an integer y outside pown's int32_t window (|y| >= 2^31): x's sign
// survives iff y is odd (IEEE 754-2019 Section 9.2.1); +/-0 and +/-1 take pown's cohorts.
// A finite non-zero |x| != 1 is computed in multiple precision, as Go's math/decimal
// does: by pown for |y| < 2^62, else as e^(y ln |x|).
static D128 powHugeIntegerY(D128 x, D128 y, Round rounding, Context *ctxnull) {
    if (d128_isNaN(x)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    bool neg = d128_signFlag(x) && d128_isOddIntegral(y);
    bool yNeg = d128_signFlag(y);
    if (d128_isZero(x)) {
        if (yNeg) {
            return ctxSignalDivByZero_ctxnull(ctxnull, neg);  // +-inf, divideByZero
        }
        return d128_zero(neg, d128_qExp(x) * 9999);           // pownZER's cohort (clamped)
    }
    if (d128_isInfinite(x)) {
        return (yNeg) ? d128_zero(neg, 0) : d128_infinity(neg);
    }
    // |x| == 1: pown's cohort, clamp(y*Q(x), -33, 0); |y| >= 2^31 and Q(x) <= 0.
    if (cmpMagFnzFnz(x, D128_POW_ONE) == 0) {
        int q = (d128_qExp(x) < 0 && !yNeg) ? -33 : 0;
        return d128_oneWithQExp(neg, q);
    }
    (void)neg; // multiPrecisionPow128 gives x's sign to an odd y
    return roundUnroundedResult_ctxnull(multiPrecisionPow128(unpackedFromD128(x), unpackedFromD128(y)), rounding,
                                        ctxnull);
}

// pow(+/-0, y), y finite non-integer. Sign is always positive (y can't be odd).
static D128 powZerFnz(D128 y, Context *ctxnull) {
    if (d128_signFlag(y)) { return ctxSignalDivByZero_ctxnull(ctxnull, false); } // y < 0 -> +inf
    return d128_zero(false, 0);                                          // y > 0 -> +0
}

// pow(+/-inf, y), y finite non-integer.
static D128 powInfFnz(D128 y) {
    if (d128_signFlag(y)) { return d128_zero(false, 0); } // y < 0 -> +0
    return D128_POS_INFINITY;                             // y > 0 -> +inf
}

// pow(x, +/-inf), x finite non-zero or +/-inf.
static D128 powFnzInf(D128 x, D128 y) {
    if (d128_isFiniteNonzero(x) && cmpMagFnzFnz(x, D128_POW_ONE) == 0) { return d128_fromInt64(1); }
    bool xLessThanOne = d128_isFiniteNonzero(x) && d128_sciExp(x) < 0;
    bool yNeg = d128_signFlag(y);
    return (xLessThanOne != yNeg) ? d128_zero(false, 0) : D128_POS_INFINITY;
}

static D128 powFnzFnz(D128 x, D128 y, Round rounding, Context *ctxnull) {
    // Negative base with non-integer exponent -> invalid.
    if (d128_signFlag(x)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull,
                                             INVALID_CAUSE_POWER_OF_NEG_BASE_NON_INTEGER_EXPONENT, D128_QNAN0);
    }
    // Fixed point first (decimal128-c-libbid's method): it decides nearly every result.
    // What it leaves (exact results, which take the preferred exponent; results within
    // its error of a rounding boundary; the ends of the range) takes the multiple-
    // precision path.
    D128 r;
    if (d128_powFixedPoint(&r, x, y, rounding, ctxnull)) { return r; }
    return roundUnroundedResult_ctxnull(multiPrecisionPow128(unpackedFromD128(x), unpackedFromD128(y)), rounding,
                                        ctxnull);
}

bool d128_isExactIntegral(D128 x) {
    if (!d128_isFinite(x)) { return false; }
    if (d128_isZero(x)) { return true; }
    int q = d128_qExp(x);
    if (q >= 0) { return true; }
    int drop = -q;
    int digitLen = d128_digitLen(x);
    if (drop >= digitLen) { return false; } // |x| < 1, nonzero
    Quot128Residue qr = div_128_pow10_q128res(d128_u128(x), drop);
    return qr.residue == RESIDUE_EXACT;
}

// True iff x is an odd integer. The caller guarantees x is an exact integer.
static bool d128_isOddIntegral(D128 x) {
    int q = d128_qExp(x);
    if (q > 0) { return false; } // a multiple of 10
    U128 c = d128_u128(x);
    if (q == 0) { return (c.dw0 & 1) != 0; }
    Quot128Residue qr = div_128_pow10_q128res(c, -q);
    return (qr.quotDw0 & 1) != 0;
}

// MARK: ladder
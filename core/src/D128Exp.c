// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Exp.h"

#include <stddef.h> // NULL

#include "D128Pow.h"                  // d128_isExactIntegral
#include "D128Pown.h"                 // d128_pown_rnd_ctxnull
#include "D128ToIntegral.h"           // d128_toInt64TowardZero_ctxnull
#include "Finalize.h"                 // finalizeOverflow_ctxnull, finalizeUnderflowFullySwamped
#include "FixedPointElementary.h"     // fixedPointExp, fixedPointExp2, fixedPointExp10, FIXED_POINT_BASE_*
#include "MultiPrecisionElementary.h" // multiPrecisionExp128, multiPrecisionExp2_128, multiPrecisionExp10_128
#include "Verify.h"
#include "Round05Up.h"

static D128 expDispatch(D128 x, int base, Round rounding, Context *ctxnull);

// exp(x) = e^x, exp2(x) = 2^x and exp10(x) = 10^x. A finite non-zero x is computed in fixed point
// first (FixedPointElementary.c, decimal128-c-libbid's method), which decides nearly every
// result; the rest are computed in multiple precision to as many digits as the rounding
// needs (MultiPrecisionElementary.c, Go's math/decimal method). Either way the result is
// rounded once: correctly rounded in every rounding direction. 2^n for a whole number n is
// pown(2, n), and 10^n is exact.

D128 d128_exp_tte(D128 x) { return d128_exp_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_exp_rnd(D128 x, Round rnd) { return d128_exp_rnd_ctxnull(x, rnd, NULL); }
D128 d128_exp_ctx(D128 x, Context *ctx) { return d128_exp_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_exp_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_exp_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return expDispatch(x, FIXED_POINT_BASE_E, rounding, ctxnull);
}
D128 d128_exp2_tte(D128 x) { return d128_exp2_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_exp2_rnd(D128 x, Round rnd) { return d128_exp2_rnd_ctxnull(x, rnd, NULL); }
D128 d128_exp2_ctx(D128 x, Context *ctx) { return d128_exp2_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_exp2_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_exp2_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return expDispatch(x, FIXED_POINT_BASE_2, rounding, ctxnull);
}
D128 d128_exp10_tte(D128 x) { return d128_exp10_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_exp10_rnd(D128 x, Round rnd) { return d128_exp10_rnd_ctxnull(x, rnd, NULL); }
D128 d128_exp10_ctx(D128 x, Context *ctx) { return d128_exp10_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_exp10_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_exp10_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return expDispatch(x, FIXED_POINT_BASE_10, rounding, ctxnull);
}

static D128 expDispatch(D128 x, int base, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, expDispatch(x, base, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (d128_isFinite(x)) {
        if (d128_isZero(x)) {
            return d128_fromInt64(1); // exp(+-0) = 1 exactly
        }
        // |x| >= 10^6: the result overflows (x > 0) or underflows to 0 (x < 0).
        if (d128_sciExp(x) >= 6) {
            return (d128_signFlag(x)) ? finalizeUnderflowFullySwamped(false, rounding, ctxnull)
                                      : finalizeOverflow_ctxnull(false, rounding, ctxnull);
        }
        D128 fixed;
        UnpackedDecimal d;
        UnroundedResult r;
        switch (base) {
        case FIXED_POINT_BASE_2:
            // 2^n for a whole number n (below 10^6 in size) is pown(2, n): exact when 34
            // digits hold it, with the preferred exponent 0 or as near as they allow.
            if (d128_isExactIntegral(x)) {
                return d128_pown_rnd_ctxnull(d128_fromInt64(2), (int)d128_toInt64TowardZero_ctxnull(x, NULL),
                                             rounding, ctxnull);
            }
            if (fixedPointExp2(x, rounding, ctxnull, &fixed)) { return fixed; }
            d = unpackedFromD128(x);
            r = multiPrecisionExp2_128(d);
            break;
        case FIXED_POINT_BASE_10:
            if (fixedPointExp10(x, rounding, ctxnull, &fixed)) { return fixed; }
            d = unpackedFromD128(x);
            r = multiPrecisionExp10_128(d);
            break;
        default:
            if (fixedPointExp(x, rounding, ctxnull, &fixed)) { return fixed; }
            d = unpackedFromD128(x);
            r = multiPrecisionExp128(d);
            break;
        }
        return roundUnroundedResult_ctxnull(r, rounding, ctxnull);
    }
    if (d128_isNaN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isInfinite(x));
    if (d128_signFlag(x)) {
        return d128_zero(false, 0); // exp(-inf) = +0
    }
    return D128_POS_INFINITY; // exp(+inf) = +inf
}

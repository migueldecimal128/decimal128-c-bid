// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Hyperbolic.h"

#include <stddef.h> // NULL

#include "CalcBitLenDigitLen.h"   // digitLen_u128
#include "D128LogBScaleB.h"       // d128_fromInt64QExp_ctxnull
#include "Finalize.h"             // finalizeOverflow_ctxnull
#include "FixedPointElementary.h" // fixedNudge
#include "FixedPointExpLog.h"     // u128, fixed_ten
#include "FixedPointHyperbolic.h" // fixedPointHyperbolic
#include "InvalidCause.h"
#include "Round05Up.h"
#include "WidePrecisionKernel.h"  // widePrecisionHyperbolic

// sinh, cosh, tanh, asinh, acosh and atanh, ported from decimal128-c-libbid 648b420
// (src/bid128_trig.c, hyper): the special values of IEEE 754-2019 9.2.1; for |x| below 10^-20,
// x (or 1 for cosh) nudged by the next term of the series; tanh of |x| from 100 up, 1 nudged
// down; sinh and cosh of |x| from 10^5 up, overflow; the rest in fixed point
// (FixedPointHyperbolic.c) or, when its error bound does not decide the rounding, in the
// wide-precision kernel (WidePrecisionKernel.c): correctly rounded. None of these values is exact: a function of a
// nonzero algebraic number with a transcendental value (Lindemann-Weierstrass).

static D128 hyperbolic(WideHyperbolic fn, D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, hyperbolic(fn, x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = hyperbolic(fn, x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isNaN(x)) { return ctxNanOperand1_ctxnull(ctxnull, x); }
    bool neg = d128_signFlag(x);
    if (d128_isInfinite(x)) {
        if ((fn == WIDE_ATANH) || ((fn == WIDE_ACOSH) && neg)) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_OUTSIDE_DOMAIN, D128_QNAN0);
        }
        if (fn == WIDE_TANH) { return d128_fromInt64QExp_ctxnull(neg ? -1 : 1, 0, ctxnull); }
        return ((fn == WIDE_COSH) || !neg) ? D128_POS_INFINITY : D128_NEG_INFINITY;
    }
    if (d128_isZero(x)) {
        if (fn == WIDE_COSH) { return d128_fromInt64QExp_ctxnull(1, 0, ctxnull); }
        if (fn == WIDE_ACOSH) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_OUTSIDE_DOMAIN, D128_QNAN0);
        }
        return d128_zero(neg, 0);
    }
    U128 cx = d128_u128(x);
    u128 c = u128_of((uint64_t)cx.dw1, (uint64_t)cx.dw0);
    int q = d128_qExp(x);
    int n = digitLen_u128((uint64_t)cx.dw0, (uint64_t)cx.dw1);
    if ((fn == WIDE_ACOSH) || (fn == WIDE_ATANH)) {
        bool one = (q + n == 1) && !u128_lt(c, fixed_ten(n - 1)) && !u128_lt(fixed_ten(n - 1), c);
        bool below = q + n < 1;
        if (one && (fn == WIDE_ATANH)) { return ctxSignalDivByZero_ctxnull(ctxnull, neg); }
        if (one && !neg) { return d128_zero(false, 0); } // acosh(1)
        if ((fn == WIDE_ATANH) ? !below : (below || neg)) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_OUTSIDE_DOMAIN, D128_QNAN0);
        }
    }
    if (q + n <= -20) { // 1 + x^2/2, or x and a term in x^3
        if (fn == WIDE_COSH) { return fixedNudge(false, u128_of(0, 1), 0, true, rounding, ctxnull); }
        return fixedNudge(neg, c, q, (fn == WIDE_SINH) || (fn == WIDE_ATANH), rounding, ctxnull);
    }
    if ((fn == WIDE_TANH) && (q + n > 2)) { return fixedNudge(neg, u128_of(0, 1), 0, false, rounding, ctxnull); } // 1 - 2e^-2|x|
    if (fn == WIDE_COSH) { neg = false; }
    if (((fn == WIDE_SINH) || (fn == WIDE_COSH)) && (q + n > 5)) { return finalizeOverflow_ctxnull(neg, rounding, ctxnull); }
    D128 r;
    if (fixedPointHyperbolic(fn, neg, c, q, rounding, ctxnull, &r)) { return r; }
    return widePrecisionHyperbolic(fn, neg, c, q, rounding, ctxnull);
}

#define HYPERBOLIC_ENTRIES(name, FN)                                                                         \
    D128 d128_##name##_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {                                \
        return hyperbolic(FN, x, rounding, ctxnull);                                                         \
    }                                                                                                        \
    D128 d128_##name##_tte(D128 x) { return hyperbolic(FN, x, ROUND_TIES_TO_EVEN, NULL); }                   \
    D128 d128_##name##_rnd(D128 x, Round rnd) { return hyperbolic(FN, x, rnd, NULL); }                       \
    D128 d128_##name##_ctx(D128 x, Context *ctx) { return hyperbolic(FN, x, ctx->round, ctx); }

HYPERBOLIC_ENTRIES(sinh, WIDE_SINH)
HYPERBOLIC_ENTRIES(cosh, WIDE_COSH)
HYPERBOLIC_ENTRIES(tanh, WIDE_TANH)
HYPERBOLIC_ENTRIES(asinh, WIDE_ASINH)
HYPERBOLIC_ENTRIES(acosh, WIDE_ACOSH)
HYPERBOLIC_ENTRIES(atanh, WIDE_ATANH)

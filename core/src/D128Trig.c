// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Trig.h"

#include <stddef.h> // NULL

#include "CalcBitLenDigitLen.h"   // digitLen_u128
#include "D128LogBScaleB.h"       // d128_fromInt64QExp_ctxnull
#include "FixedPointElementary.h" // fixedNudge
#include "FixedPointExpLog.h"     // u128
#include "FixedPointTrig.h"       // fixedPointTrig
#include "InvalidCause.h"
#include "Round05Up.h"
#include "Base2FloatKernel.h" // base2FloatTrig

// sin, cos and tan, after decimal128-c-libbid 648b420 (src/bid128_trig.c, trig) for the special
// values and the tiny arguments: for |x| below 10^-20, x nudged toward zero (sin, x - x^3/6) or
// away from it (tan, x + x^3/3), and 1 nudged down (cos, 1 - x^2/2). The rest in fixed point
// (FixedPointTrig.c) for |x| below 10^38, with a 4-word series behind it for |x| below 10^-3,
// and otherwise, or when its error bound does not decide
// the rounding, in the base-2 float kernel (Base2FloatKernel.c), whose reduction takes any
// exponent: correctly rounded.

static D128 trigImpl(TrigFunction fn, D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, trigImpl(fn, x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = trigImpl(fn, x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isNaN(x)) { return ctxNanOperand1_ctxnull(ctxnull, x); }
    if (d128_isInfinite(x)) { return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_OUTSIDE_DOMAIN, D128_QNAN0); }
    bool neg = d128_signFlag(x);
    if (d128_isZero(x)) {
        if (fn == TRIG_FUNCTION_COS) { return d128_fromInt64QExp_ctxnull(1, 0, ctxnull); }
        return d128_zero(neg, 0);
    }
    U128 cx = d128_u128(x);
    u128 c = pack_128_64x64((uint64_t)cx.dw1, (uint64_t)cx.dw0);
    int q = d128_qExp(x);
    int n = digitLen_u128((uint64_t)cx.dw0, (uint64_t)cx.dw1);
    if (q + n <= -20) { // 1 - x^2/2, or x and a term in x^3
        if (fn == TRIG_FUNCTION_COS) { return fixedNudge(false, pack_128_64x64(0, 1), 0, false, rounding, ctxnull); }
        return fixedNudge(neg, c, q, fn == TRIG_FUNCTION_TAN, rounding, ctxnull);
    }
    D128 r;
    if ((q + n <= 38) && fixedPointTrig(&r, fn, neg, c, q, rounding, ctxnull)) { return r; }
    if ((q + n <= -3) && fixedPointTrigNearZero(&r, fn, neg, c, q, rounding, ctxnull)) { return r; }
    return base2FloatTrig(fn, neg, c, q, rounding, ctxnull);
}

#define TRIG_ENTRIES(name, FN)                                                                               \
    D128 d128_##name##_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {                                \
        return trigImpl(FN, x, rounding, ctxnull);                                                               \
    }                                                                                                        \
    D128 d128_##name##_tte(D128 x) { return trigImpl(FN, x, ROUND_TIES_TO_EVEN, NULL); }                         \
    D128 d128_##name##_rnd(D128 x, Round rnd) { return trigImpl(FN, x, rnd, NULL); }                             \
    D128 d128_##name##_ctx(D128 x, Context *ctx) { return trigImpl(FN, x, ctx->round, ctx); }

TRIG_ENTRIES(sin, TRIG_FUNCTION_SIN)
TRIG_ENTRIES(cos, TRIG_FUNCTION_COS)
TRIG_ENTRIES(tan, TRIG_FUNCTION_TAN)

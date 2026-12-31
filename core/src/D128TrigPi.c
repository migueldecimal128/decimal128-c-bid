// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128TrigPi.h"

#include <stddef.h> // NULL

#include "CalcBitLenDigitLen.h"  // digitLen_u128
#include "D128LogBScaleB.h"      // d128_fromInt64QExp_ctxnull
#include "FixedPointElementary.h" // fixedNudge
#include "FixedPointExpLog.h"    // u128, powerOfTen128
#include "FixedPointTrig.h"      // fixedPointTrigPi
#include "InvalidCause.h"
#include "Round05Up.h"
#include "Base2FloatKernel.h" // base2FloatTrigPi

// sinPi, cosPi and tanPi. x = c 10^-k is reduced exactly, in integers: its fraction of a
// revolution (2 half-revolutions; 1 for tanPi) is N / 10^k, which the symmetries fold to g in
// (0, 1/4], and the result is sin, cos, tan or cot of pi g. An integer x (k at most 0) and the
// folds that land on 0, 1/4 or 1/2 are the exact results; the rest go to the fixed-point kernels
// (FixedPointTrig.c) or, when their error bound does not decide the rounding, to the base-2
// float kernel (Base2FloatKernel.c).

static D128 kernel(TrigPiFunction fn, bool neg, u128 n, int k, int a, Round rounding, Context *ctxnull) {
    if ((fn == TRIG_PI_FUNCTION_COS) && (digitLen_u128(u128_lo(n), u128_hi(n)) - k <= -18)) {
        // cos pi g = 1 - (pi g)^2/2 + ..., g below 10^-18: less than a tenth of a unit below 1
        return fixedNudge(neg, pack_128_64x64(0, 1), 0, false, rounding, ctxnull);
    }
    D128 r;
    if (fixedPointTrigPi(&r, fn, neg, n, k, a, rounding, ctxnull)) { return r; }
    return base2FloatTrigPi(fn, neg, n, k, a, rounding, ctxnull);
}

static D128 one(bool neg, Context *ctxnull) { return d128_fromInt64QExp_ctxnull(neg ? -1 : 1, 0, ctxnull); }

// fn is TRIG_PI_FUNCTION_SIN, _COS or _TAN: the public function being computed.
static D128 trigPiImpl(TrigPiFunction fn, D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, trigPiImpl(fn, x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = trigPiImpl(fn, x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isNaN(x)) { return ctxNanOperand1_ctxnull(ctxnull, x); }
    if (d128_isInfinite(x)) { return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_OUTSIDE_DOMAIN, D128_QNAN0); }
    bool xneg = d128_signFlag(x);
    U128 cx = d128_u128(x);
    u128 c = pack_128_64x64((uint64_t)cx.dw1, (uint64_t)cx.dw0);
    int k = -d128_qExp(x);
    if (u128_is0(c) || (k <= 0)) { // an integer: its multiples of 10 are even
        bool odd = (k == 0) && ((u128_lo(c) & 1) != 0);
        if (fn == TRIG_PI_FUNCTION_COS) { return one(odd, ctxnull); }
        return d128_zero((fn == TRIG_PI_FUNCTION_TAN) ? (xneg != odd) : xneg, 0); // 9.2.1
    }
    if (k > 34) { // |x| below 1/10
        return kernel(fn, (fn == TRIG_PI_FUNCTION_COS) ? false : xneg, c, k, 0, rounding, ctxnull);
    }
    // |x| = m + lo / 10^k, m odd or even
    bool odd;
    u128 d = powerOfTen128(k), lo = fixedFractionOfTen(&odd, c, k);
    if (u128_is0(lo)) {
        if (fn == TRIG_PI_FUNCTION_COS) { return one(odd, ctxnull); }
        return d128_zero((fn == TRIG_PI_FUNCTION_TAN) ? (xneg != odd) : xneg, 0);
    }
    u128 lo2 = u128_add(lo, lo);
    if (fn == TRIG_PI_FUNCTION_TAN) {
        if (!u128_lt(lo2, d) && !u128_lt(d, lo2)) { return ctxSignalDivByZero_ctxnull(ctxnull, xneg != odd); } // 9.2.1
        bool neg = xneg;
        if (u128_lt(d, lo2)) { // tan pi (1 - f) = -tan pi f
            lo = u128_sub(d, lo);
            lo2 = u128_add(lo, lo);
            neg = !neg;
        }
        u128 lo4 = u128_add(lo2, lo2);
        if (!u128_lt(lo4, d) && !u128_lt(d, lo4)) { return one(neg, ctxnull); }
        if (u128_lt(lo4, d)) { return kernel(TRIG_PI_FUNCTION_TAN, neg, lo, k, 0, rounding, ctxnull); }
        return kernel(TRIG_PI_FUNCTION_COT, neg, u128_sub(d, lo2), k, 1, rounding, ctxnull); // tan pi f = cot pi (1/2 - f)
    }
    // sin pi (m + f) = (-1)^m sin pi f, cos pi (m + f) = (-1)^m cos pi f
    bool neg = (fn == TRIG_PI_FUNCTION_SIN) ? (xneg != odd) : odd;
    if (u128_lt(d, lo2)) { // sin pi (1 - f) = sin pi f, cos pi (1 - f) = -cos pi f
        lo = u128_sub(d, lo);
        lo2 = u128_add(lo, lo);
        if (fn == TRIG_PI_FUNCTION_COS) { neg = !neg; }
    }
    if (!u128_lt(lo2, d)) { return (fn == TRIG_PI_FUNCTION_SIN) ? one(neg, ctxnull) : d128_zero(false, 0); } // f = 1/2
    u128 lo4 = u128_add(lo2, lo2);
    bool near = !u128_lt(d, lo4); // f at most 1/4: the kernel of the function itself
    TrigPiFunction kn = ((fn == TRIG_PI_FUNCTION_SIN) == near) ? TRIG_PI_FUNCTION_SIN : TRIG_PI_FUNCTION_COS;
    if (near) { return kernel(kn, neg, lo, k, 0, rounding, ctxnull); }
    return kernel(kn, neg, u128_sub(d, lo2), k, 1, rounding, ctxnull); // sin pi f = cos pi (1/2 - f)
}

#define TRIG_PI_ENTRIES(name, FN)                                                                            \
    D128 d128_##name##_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {                                \
        return trigPiImpl(FN, x, rounding, ctxnull);                                                             \
    }                                                                                                        \
    D128 d128_##name##_tte(D128 x) { return trigPiImpl(FN, x, ROUND_TIES_TO_EVEN, NULL); }                       \
    D128 d128_##name##_rnd(D128 x, Round rnd) { return trigPiImpl(FN, x, rnd, NULL); }                           \
    D128 d128_##name##_ctx(D128 x, Context *ctx) { return trigPiImpl(FN, x, ctx->round, ctx); }

TRIG_PI_ENTRIES(sinPi, TRIG_PI_FUNCTION_SIN)
TRIG_PI_ENTRIES(cosPi, TRIG_PI_FUNCTION_COS)
TRIG_PI_ENTRIES(tanPi, TRIG_PI_FUNCTION_TAN)

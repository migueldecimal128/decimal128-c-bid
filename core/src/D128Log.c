// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Log.h"

#include <stddef.h> // NULL

#include "CalcBitLenDigitLen.h" // d128_digitLen
#include "FixedPointElementary.h" // fixedPointLog, FIXED_POINT_BASE_*
#include "MultiPrecisionElementary.h" // multiPrecisionLog128, multiPrecisionLog2_128
#include "PrimitiveTables.h"    // cmp_int_128x128_pow10
#include "Verify.h"
#include "Round05Up.h"

static D128 logDispatch(D128 x, int base, Round rounding, Context *ctxnull);
static D128 logImplFNZ(D128 x, int base, Round rounding, Context *ctxnull);

// Natural log, base-2 log and base-10 log. A finite x above zero is computed in fixed point first
// (FixedPointElementary.c, decimal128-c-libbid's method), which decides nearly every
// result; the rest are computed in multiple precision to as many digits as the rounding
// needs (MultiPrecisionElementary.c, Go's math/decimal method). Either way the result is
// rounded once: correctly rounded in every rounding direction.

D128 d128_log_tte(D128 x) { return d128_log_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_log_rnd(D128 x, Round rnd) { return d128_log_rnd_ctxnull(x, rnd, NULL); }
D128 d128_log_ctx(D128 x, Context *ctx) { return d128_log_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_log_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_log_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return logDispatch(x, FIXED_POINT_BASE_E, rounding, ctxnull);
}
D128 d128_log2_tte(D128 x) { return d128_log2_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_log2_rnd(D128 x, Round rnd) { return d128_log2_rnd_ctxnull(x, rnd, NULL); }
D128 d128_log2_ctx(D128 x, Context *ctx) { return d128_log2_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_log2_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_log2_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return logDispatch(x, FIXED_POINT_BASE_2, rounding, ctxnull);
}
D128 d128_log10_tte(D128 x) { return d128_log10_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_log10_rnd(D128 x, Round rnd) { return d128_log10_rnd_ctxnull(x, rnd, NULL); }
D128 d128_log10_ctx(D128 x, Context *ctx) { return d128_log10_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_log10_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_log10_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return logDispatch(x, FIXED_POINT_BASE_10, rounding, ctxnull);
}

// The IEEE 754-2019 Section 9.2 special cases of log, log2 and log10 (zero,
// negative, NaN, infinity, and log10 of an exact power of ten); any other
// finite x goes to logImplFNZ.
static D128 logDispatch(D128 x, int base, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, logDispatch(x, base, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (d128_isFinite(x)) {
        if (d128_isZero(x)) {
            return ctxSignalDivByZero_ctxnull(ctxnull, true); // log(+-0) = -inf
        }
        if (d128_signFlag(x)) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_LOG_OF_NEG_NUMBER, D128_QNAN0);
        }
        if (base == FIXED_POINT_BASE_10 && isExactPowerOf10(x)) {
            return d128_fromInt64(d128_sciExp(x)); // log10(10^n) = n exactly
        }
        return logImplFNZ(x, base, rounding, ctxnull);
    }
    if (d128_isNaN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isInfinite(x));
    if (d128_signFlag(x)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_LOG_OF_NEG_NUMBER, D128_QNAN0);
    }
    return D128_POS_INFINITY; // log(+inf) = +inf
}

// ln(x), log2(x) or log10(x) for a finite x above zero, rounded once into D128. ln(1) = 0
// is the one exact natural log; log10's exact results take the fast path above; log2 of a
// power of two, 2^k, is k, which the fixed point leaves undecided and the multiple-precision
// path finds.
static D128 logImplFNZ(D128 x, int base, Round rounding, Context *ctxnull) {
    D128 r;
    if (fixedPointLog(x, base, rounding, ctxnull, &r)) { return r; }
    UnpackedDecimal d = unpackedFromD128(x);
    UnroundedResult u = (base == FIXED_POINT_BASE_2) ? multiPrecisionLog2_128(d)
                                                     : multiPrecisionLog128(d, base == FIXED_POINT_BASE_10);
    return roundUnroundedResult_ctxnull(u, rounding, ctxnull);
}

// True iff x is exactly an integer power of ten (1 * 10^n) -- the log10 fast path.
bool isExactPowerOf10(D128 x) {
    int digitLen = d128_digitLen(x);
    U128 c = d128_u128(x);
    return cmp_int_128x128_pow10(c.dw0, c.dw1, digitLen - 1) == 0;
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128LogP1ExpM1.h"

#include <stddef.h> // NULL

#include "D128ArithCompare.h"         // cmpMagFnzFnz
#include "Finalize.h"                 // finalizeOverflow_ctxnull
#include "FixedPointElementary.h"     // fixedPointLogOnePlus, fixedPointExpMinusOne
#include "InvalidCause.h"
#include "MultiPrecisionElementary.h" // multiPrecisionLogOnePlus128, multiPrecisionExpMinusOne128
#include "Verify.h"
#include "Round05Up.h"

static const D128 D128_LOGP1_ONE = D128_INIT_FINITE(0, 0, 1);
static const D128 D128_EXP10M1_OVERFLOW = D128_INIT_FINITE(0, 0, 6200);
static const D128 D128_EXP2M1_OVERFLOW = D128_INIT_FINITE(0, 0, 21000);

// ln(1 + x), log2(1 + x), log10(1 + x), e^x - 1, 2^x - 1 and 10^x - 1. A finite non-zero x is
// computed in fixed point first (FixedPointElementary.c, decimal128-c-libbid's method),
// which decides nearly every result; the rest are computed in multiple precision to as
// many digits as the rounding needs (MultiPrecisionElementary.c, Go's math/decimal
// method). Either way the result is rounded once: correctly rounded in every rounding
// direction. The exact results are log2(1 + x) = k for
// 1 + x = 2^k, log10(1 + x) = k for 1 + x = 10^k, and 2^k - 1 and 10^k - 1 for an integer k
// when 34 digits hold them.

#define LOGP1_BASE_E 0
#define LOGP1_BASE_2 2
#define LOGP1_BASE_10 10

static D128 logP1Dispatch(D128 x, int base, Round rounding, Context *ctxnull);
static D128 expM1NonFinite(D128 x, Context *ctxnull);
static D128 logP1FNZ(D128 x, int base, Round rounding, Context *ctxnull);
static D128 expM1FNZ(D128 x, Round rounding, Context *ctxnull);
static D128 exp10M1FNZ(D128 x, Round rounding, Context *ctxnull);
static D128 exp2M1FNZ(D128 x, Round rounding, Context *ctxnull);

// MARK: - Ladders

D128 d128_logp1_tte(D128 x) { return d128_logp1_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_logp1_rnd(D128 x, Round rnd) { return d128_logp1_rnd_ctxnull(x, rnd, NULL); }
D128 d128_logp1_ctx(D128 x, Context *ctx) { return d128_logp1_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_logp1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_logp1_rnd_ctxnull(x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_logp1_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return logP1Dispatch(x, LOGP1_BASE_E, rounding, ctxnull);
}
D128 d128_log2p1_tte(D128 x) { return d128_log2p1_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_log2p1_rnd(D128 x, Round rnd) { return d128_log2p1_rnd_ctxnull(x, rnd, NULL); }
D128 d128_log2p1_ctx(D128 x, Context *ctx) { return d128_log2p1_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_log2p1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_log2p1_rnd_ctxnull(x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_log2p1_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return logP1Dispatch(x, LOGP1_BASE_2, rounding, ctxnull);
}
D128 d128_log10p1_tte(D128 x) { return d128_log10p1_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_log10p1_rnd(D128 x, Round rnd) { return d128_log10p1_rnd_ctxnull(x, rnd, NULL); }
D128 d128_log10p1_ctx(D128 x, Context *ctx) { return d128_log10p1_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_log10p1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_log10p1_rnd_ctxnull(x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_log10p1_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return logP1Dispatch(x, LOGP1_BASE_10, rounding, ctxnull);
}
D128 d128_expm1_tte(D128 x) { return d128_expm1_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_expm1_rnd(D128 x, Round rnd) { return d128_expm1_rnd_ctxnull(x, rnd, NULL); }
D128 d128_expm1_ctx(D128 x, Context *ctx) { return d128_expm1_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_expm1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_expm1_rnd_ctxnull(x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_expm1_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isFinite(x)) {
        if (d128_isZero(x)) { return x; } // expm1(+-0) = +-0
        return expM1FNZ(x, rounding, ctxnull);
    }
    return expM1NonFinite(x, ctxnull);
}
D128 d128_exp2m1_tte(D128 x) { return d128_exp2m1_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_exp2m1_rnd(D128 x, Round rnd) { return d128_exp2m1_rnd_ctxnull(x, rnd, NULL); }
D128 d128_exp2m1_ctx(D128 x, Context *ctx) { return d128_exp2m1_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_exp2m1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_exp2m1_rnd_ctxnull(x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_exp2m1_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isFinite(x)) {
        if (d128_isZero(x)) { return x; } // exp2m1(+-0) = +-0
        return exp2M1FNZ(x, rounding, ctxnull);
    }
    return expM1NonFinite(x, ctxnull);
}
D128 d128_exp10m1_tte(D128 x) { return d128_exp10m1_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_exp10m1_rnd(D128 x, Round rnd) { return d128_exp10m1_rnd_ctxnull(x, rnd, NULL); }
D128 d128_exp10m1_ctx(D128 x, Context *ctx) { return d128_exp10m1_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_exp10m1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_exp10m1_rnd_ctxnull(x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_exp10m1_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isFinite(x)) {
        if (d128_isZero(x)) { return x; } // exp10m1(+-0) = +-0
        return exp10M1FNZ(x, rounding, ctxnull);
    }
    return expM1NonFinite(x, ctxnull);
}

// Log family: -1 -> -inf with divideByZero; below -1 (and -inf) -> invalid; +inf -> +inf.
static D128 logP1Dispatch(D128 x, int base, Round rounding, Context *ctxnull) {
    if (d128_isFinite(x)) {
        if (d128_isZero(x)) { return x; }
        if (d128_signFlag(x)) {
            int cmp = cmpMagFnzFnz(x, D128_LOGP1_ONE);
            if (cmp == 0) { return ctxSignalDivByZero_ctxnull(ctxnull, true); }
            if (cmp > 0) { return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_LOG_OF_NEG_NUMBER, D128_QNAN0); }
        }
        return logP1FNZ(x, base, rounding, ctxnull);
    }
    if (d128_isNaN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isInfinite(x));
    if (d128_signFlag(x)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_LOG_OF_NEG_NUMBER, D128_QNAN0);
    }
    return D128_POS_INFINITY;
}

// Exp family: +inf -> +inf, -inf -> -1 exactly, NaN propagates.
static D128 expM1NonFinite(D128 x, Context *ctxnull) {
    if (d128_isNaN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isInfinite(x));
    return (d128_signFlag(x)) ? d128_fromInt64(-1) : D128_POS_INFINITY;
}

// ln(1 + x) / ln(base) for a finite non-zero x > -1.
static D128 logP1FNZ(D128 x, int base, Round rounding, Context *ctxnull) {
    D128 r;
    if (fixedPointLogOnePlus(x, base, rounding, ctxnull, &r)) { return r; }
    return roundUnroundedResult_ctxnull(multiPrecisionLogOnePlus128(unpackedFromD128(x), base), rounding, ctxnull);
}

// e^x - 1 for a finite non-zero x.
static D128 expM1FNZ(D128 x, Round rounding, Context *ctxnull) {
    if (!d128_signFlag(x) && (d128_sciExp(x) >= 6)) { return finalizeOverflow_ctxnull(false, rounding, ctxnull); }
    D128 r;
    if (fixedPointExpMinusOne(x, FIXED_POINT_BASE_E, rounding, ctxnull, &r)) { return r; }
    // x <= -10^6 is -1 and a little: the multiple-precision path says so without the exponential.
    D128 t = (d128_sciExp(x) >= 6) ? d128_fromInt64(-1000000) : x;
    return roundUnroundedResult_ctxnull(multiPrecisionExpMinusOne128(unpackedFromD128(t), LOGP1_BASE_E), rounding, ctxnull);
}

// 10^x - 1 for a finite non-zero x.
static D128 exp10M1FNZ(D128 x, Round rounding, Context *ctxnull) {
    if (!d128_signFlag(x) && (cmpMagFnzFnz(x, D128_EXP10M1_OVERFLOW) > 0)) {
        return finalizeOverflow_ctxnull(false, rounding, ctxnull); // x > 6200
    }
    D128 r;
    if (fixedPointExpMinusOne(x, FIXED_POINT_BASE_10, rounding, ctxnull, &r)) { return r; }
    // x <= -10^6 is -1 and a little, as for x = -10^6.
    D128 t = (d128_sciExp(x) >= 6) ? d128_fromInt64(-1000000) : x;
    return roundUnroundedResult_ctxnull(multiPrecisionExpMinusOne128(unpackedFromD128(t), LOGP1_BASE_10), rounding, ctxnull);
}

// 2^x - 1 for a finite non-zero x.
static D128 exp2M1FNZ(D128 x, Round rounding, Context *ctxnull) {
    if (!d128_signFlag(x) && (cmpMagFnzFnz(x, D128_EXP2M1_OVERFLOW) > 0)) {
        return finalizeOverflow_ctxnull(false, rounding, ctxnull); // x > 21000: 2^x > 10^6321
    }
    D128 r;
    if (fixedPointExpMinusOne(x, FIXED_POINT_BASE_2, rounding, ctxnull, &r)) { return r; }
    // x <= -10^6 is -1 and a little, as for x = -10^6.
    D128 t = (d128_sciExp(x) >= 6) ? d128_fromInt64(-1000000) : x;
    return roundUnroundedResult_ctxnull(multiPrecisionExpMinusOne128(unpackedFromD128(t), LOGP1_BASE_2), rounding, ctxnull);
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Powr.h"

#include <stddef.h> // NULL

#include "D128ArithCompare.h"         // cmpMagFnzFnz
#include "D128Pow.h"                  // d128_pow_rnd_ctxnull
#include "InvalidCause.h"
#include "MultiPrecisionElementary.h" // multiPrecisionPreferredPowerExponent, unpackedFromD128
#include "Round05Up.h"

static const D128 D128_POWR_ONE = D128_INIT_FINITE(0, 0, 1);

// powr(x, y) = x^y as exp(y log(x)) (IEEE 754-2019 9.2): its domain excludes negative x, and its
// special cases are its own (9.2.1). For a finite x above zero and a finite nonzero y it is pow,
// whose value and preferred exponent floor(y Q(x)) it shares.

static D128 powrInvalid(Context *ctxnull) {
    return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_POWER_OF_NEG_BASE_NON_INTEGER_EXPONENT,
                                             D128_QNAN0);
}

D128 d128_powr_tte(D128 x, D128 y) { return d128_powr_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_powr_rnd(D128 x, D128 y, Round rnd) { return d128_powr_rnd_ctxnull(x, y, rnd, NULL); }
D128 d128_powr_ctx(D128 x, D128 y, Context *ctx) { return d128_powr_rnd_ctxnull(x, y, ctx->round, ctx); }

D128 d128_powr_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY2(x, y, d128_powr_rnd_ctxnull(x, y, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_powr_rnd_ctxnull(x, y, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    // powr(qNaN, y) and powr(x, qNaN) are qNaN; a signaling NaN signals invalid.
    if (d128_isNaN(x) || d128_isNaN(y)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    bool xZero = d128_isZero(x), xInf = d128_isInfinite(x);
    if (d128_signFlag(x) && !xZero) {
        return powrInvalid(ctxnull); // x < 0, -inf included
    }
    if (d128_isZero(y)) {
        // powr(+-0, +-0) and powr(+inf, +-0) are invalid; powr(x, +-0) is 1 for finite x > 0.
        return (xZero || xInf) ? powrInvalid(ctxnull) : d128_fromInt64(1);
    }
    bool yNeg = d128_signFlag(y), yInf = d128_isInfinite(y);
    if (xZero) {
        if (yNeg) {
            // powr(+-0, -inf) is +inf; powr(+-0, y) for finite y < 0 is +inf, a pole: divideByZero.
            return yInf ? D128_POS_INFINITY : ctxSignalDivByZero_ctxnull(ctxnull, false);
        }
        // powr(+-0, y) is +0 for y > 0: exact, with the preferred exponent floor(y Q(x)) for a
        // finite y.
        if (yInf) { return d128_zero(false, 0); }
        int64_t e = multiPrecisionPreferredPowerExponent(unpackedFromD128(y), d128_qExp(x));
        return d128_zero(false, (int32_t)e); // within +-2^24 + 1; d128_zero clamps it to the range
    }
    if (xInf) {
        if (yInf && !yNeg) { return D128_POS_INFINITY; }
        return yNeg ? d128_zero(false, 0) : D128_POS_INFINITY;
    }
    // x is finite and above zero.
    if (yInf) {
        int cmp = cmpMagFnzFnz(x, D128_POWR_ONE);
        if (cmp == 0) { return powrInvalid(ctxnull); } // powr(+1, +-inf)
        return ((cmp < 0) == yNeg) ? D128_POS_INFINITY : d128_zero(false, 0);
    }
    return d128_pow_rnd_ctxnull(x, y, rounding, ctxnull);
}

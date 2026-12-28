// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Sqrt.h"

#include <stddef.h> // NULL

#include "D128StripTrailingZeros.h" // d128_stripTrailingZeros
#include "Finalize.h"               // finalize_256_ctxnull
#include "U128Arith.h"              // isZero_bool_128
#include "DivPow10WordReciprocal.h" // udiv128_pow10
#include "U256Sqrt.h"               // sqrtFloorScaled, SqrtFloor
#include "Verify.h"
#include "Round05Up.h"

static D128 sqrtMagnitudeFnz_ctxnull(D128 x, Round rounding, Context *ctxnull);
static bool isMultipleOfPow10_4(U256 s);

D128 d128_sqrt_tte(D128 x) { return d128_sqrt_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_sqrt_rnd(D128 x, Round rnd) { return d128_sqrt_rnd_ctxnull(x, rnd, NULL); }
D128 d128_sqrt_ctx(D128 x, Context *ctx) { return d128_sqrt_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_sqrt_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_sqrt_rnd_ctxnull(x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_sqrt_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isFinite(x)) {
        if (d128_isZero(x)) {
            // squareRoot(+-0) = +-0; exponent is the preferred floor(Q/2).
            return d128_zero(d128_signFlag(x), d128_qExp(x) >> 1);
        }
        if (d128_signFlag(x)) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull,
                                                 INVALID_CAUSE_SQUARE_ROOT_OF_NEG_FINITE_NON_ZERO, D128_QNAN0);
        }
        return sqrtMagnitudeFnz_ctxnull(x, rounding, ctxnull);
    }
    if (d128_isNaN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isInfinite(x));
    if (d128_signFlag(x)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_SQUARE_ROOT_OF_NEG_INFINITY, D128_QNAN0);
    }
    return D128_POS_INFINITY;
}

// Square root of a positive, finite, non-zero value, correctly rounded.
//
// The coefficient is scaled to a 75-76 digit integer `R` (parity chosen so
// `(scaleUp - rQExp)` is even, keeping the exponent halving exact). Its exact
// integer floor root `s = floor(sqrtR)` then has 38 digits -- 34 for the result
// plus 4 guard digits -- and the exact remainder `rem = R - s^2` gives the
// residue for the final round. `R`, `s^2` and the Newton intermediates all
// stay below U256's 1.157*10^77 ceiling.
static D128 sqrtMagnitudeFnz_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    SqrtFloor f = sqrtFloorScaled(d128_u128(x), d128_qExp(x), d128_digitLen(x));
    D128 result = finalize_256_ctxnull(false, f.resultQExp, f.s, f.residue, rounding, ctxnull);

    // GDAS ideal exponent floor(Q/2): reduce toward it ONLY for exact results
    // (perfect square, root <= 34 digits). Inexact results keep full precision.
    bool isExact = (f.residue == RESIDUE_EXACT) && isMultipleOfPow10_4(f.s);
    if (isExact) {
        int maxToStrip = (d128_qExp(x) >> 1) - d128_qExp(result);
        if (maxToStrip > 0) {
            return d128_stripTrailingZeros(result, maxToStrip);
        }
    }
    return result;
}

// True iff `s` is divisible by 10^4. Since `s` is always exactly 38 digits,
// this holds exactly when its root reduces to <=34 significant digits.
static bool isMultipleOfPow10_4(U256 s) {
    uint64_t w[4] = {(uint64_t)s.dw0, (uint64_t)s.dw1, (uint64_t)s.dw2, (uint64_t)s.dw3}, rem = 0;
    for (int i = 3; i >= 0; i--) { (void)udiv128_pow10(rem, w[i], 4, &rem); }
    return rem == 0;
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Rootn.h"

#include <stddef.h> // NULL

#include "D128ArithDiv.h"             // d128_divide_rnd_ctxnull
#include "D128Sqrt.h"                 // d128_sqrt_rnd_ctxnull
#include "InvalidCause.h"
#include "MultiPrecisionElementary.h" // multiPrecisionRootn128
#include "Verify.h"
#include "Round05Up.h"

static const D128 D128_ROOTN_ONE = D128_INIT_FINITE(0, 0, 1);

// rootn(x, n) = x^(1/n) for an integer n != 0. n = 1 is x itself, n = 2 a square root
// and n = -1 a reciprocal: one correctly rounded operation each. Any other n is
// computed in multiple precision to as many digits as the rounding needs
// (MultiPrecisionElementary.c, Go's math/decimal method), then rounded once: correctly
// rounded in every rounding direction. An exact root takes the preferred exponent
// floor(Q(x) / n).

static D128 rootnFNZ(D128 x, int n, Round rounding, Context *ctxnull);

D128 d128_rootn_tte(D128 x, int n) { return d128_rootn_rnd_ctxnull(x, n, ROUND_TIES_TO_EVEN, NULL); }

D128 d128_rootn_rnd(D128 x, int n, Round rnd) { return d128_rootn_rnd_ctxnull(x, n, rnd, NULL); }

D128 d128_rootn_ctx(D128 x, int n, Context *ctx) { return d128_rootn_rnd_ctxnull(x, n, ctx->round, ctx); }

D128 d128_rootn_rnd_ctxnull(D128 x, int n, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_rootn_rnd_ctxnull(x, n, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_rootn_rnd_ctxnull(x, n, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (n == 0) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_ROOTN_BAD_ARGS, D128_QNAN0);
    }
    bool xSign = d128_signFlag(x);
    bool nIsOdd = (n & 1) != 0;

    if (d128_isFinite(x)) {
        if (d128_isZero(x)) {
            // rootn(+-0, n): n < 0 -> +-inf (divideByZero); n > 0 -> +-0. Sign
            // carries only for odd n.
            bool resultSign = nIsOdd && xSign;
            if (n < 0) {
                return ctxSignalDivByZero_ctxnull(ctxnull, resultSign);
            }
            return d128_zero(resultSign, 0);
        }
        if (xSign && !nIsOdd) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_ROOTN_BAD_ARGS, D128_QNAN0); // even root of negative
        }
        return rootnFNZ(x, n, rounding, ctxnull);
    }
    if (d128_isNaN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isInfinite(x));
    if (xSign && nIsOdd) {
        return (n < 0) ? d128_zero(true, 0) : D128_NEG_INFINITY; // -inf, odd n
    }
    if (xSign) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_ROOTN_BAD_ARGS, D128_QNAN0); // -inf, even n
    }
    return (n < 0) ? d128_zero(false, 0) : D128_POS_INFINITY; // +inf
}

static D128 rootnFNZ(D128 x, int n, Round rounding, Context *ctxnull) {
    switch (n) {
    case 1:
        return x;
    case 2:
        return d128_sqrt_rnd_ctxnull(x, rounding, ctxnull);
    case -1:
        return d128_divide_rnd_ctxnull(D128_ROOTN_ONE, x, rounding, ctxnull);
    default:
        break;
    }
    return roundUnroundedResult_ctxnull(multiPrecisionRootn128(unpackedFromD128(x), n), rounding, ctxnull);
}

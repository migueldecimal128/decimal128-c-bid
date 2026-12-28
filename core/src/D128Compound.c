// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Compound.h"

#include <stddef.h> // NULL

#include "Finalize.h"    // finalize_128_ctxnull
#include "InvalidCause.h"
#include "MultiPrecisionElementary.h"          // multiPrecisionCompound128
#include "U128Arith.h"   // fromLoHi_128_64x64
#include "Round05Up.h"

// IEEE 754-2019 §9.2 compound(x, n) = (1+x)^n, Go's math/decimal Compound:
// the special cases and the exact powers decided from the coefficients, and
// the rest computed in multiple precision (MultiPrecisionElementary.c) and rounded once, so that the
// results are Go's bit for bit under ties to even. Go rounds only to nearest
// with ties to even; the other rounding directions round the same 37 digits
// and sticky bit, which serve any direction. The flags are decimal128-c's: an
// x below -1 (and -inf) is an invalid operation, -1 to a negative power a
// division by zero, and the rounding signals inexact, overflow and underflow.

D128 d128_compound_tte(D128 x, int n) { return d128_compound_rnd_ctxnull(x, n, ROUND_TIES_TO_EVEN, NULL); }

D128 d128_compound_rnd(D128 x, int n, Round rnd) { return d128_compound_rnd_ctxnull(x, n, rnd, NULL); }

D128 d128_compound_ctx(D128 x, int n, Context *ctx) { return d128_compound_rnd_ctxnull(x, n, ctx->round, ctx); }

D128 d128_compound_rnd_ctxnull(D128 x, int n, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_compound_rnd_ctxnull(x, n, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_compound_rnd_ctxnull(x, n, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    UnpackedDecimal dx = {UNPACKED_FINITE, d128_signFlag(x), {0, 0}, 0};
    if (d128_isNaN(x)) {
        // compound(x, 0) is 1 for a quiet NaN (IEEE 754-2019 §9.2).
        if (n == 0 && d128_isQuietNaN(x)) {
            return d128_fromInt64(1);
        }
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    if (d128_isInfinite(x)) {
        dx.kind = UNPACKED_INFINITY;
    } else {
        U128 c = d128_u128(x);
        dx.coefficient.lo = (uint64_t)c.dw0;
        dx.coefficient.hi = (uint64_t)c.dw1;
        dx.exponent = d128_qExp(x);
    }
    UnroundedResult r = multiPrecisionCompound128(dx, n);
    switch (r.value.kind) {
    case UNPACKED_NAN:
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_COMPOUND_X_LT_NEG_ONE, D128_QNAN0);
    case UNPACKED_INFINITY:
        if (dx.kind == UNPACKED_FINITE) {
            return ctxSignalDivByZero_ctxnull(ctxnull, false); // (1 + -1)^(n<0)
        }
        return D128_POS_INFINITY; // (1 + inf)^(n>0)
    default:
        break;
    }
    U128 c = fromLoHi_128_64x64((int64_t)r.value.coefficient.lo, (int64_t)r.value.coefficient.hi);
    // c has 37 digits when sticky is set, so the rounding drops at least three
    // and the fraction below c's last digit only breaks a tie among them.
    return finalize_128_ctxnull(r.value.negative, r.value.exponent, c, r.sticky ? RESIDUE_LT_HALF : RESIDUE_EXACT, rounding,
                                ctxnull);
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaIntelNormalize.h"

#include <stddef.h> // NULL

#include "Comparison754.h"
#include "D128ArithCompare.h" // cmp754Quiet
#include "D128LogBScaleB.h"   // d128_quantumInt_ctxnull

// Mirrors decimal128-swift RosettaIntelNormalize. The shims model Intel's choice
// of NaN (first NaN wins) against the port's (sNaN first) over the data the
// operands represent: under identity BID ingress the raw operands are classified
// here as the operation under test classifies them, by d128_canonicalized (as in
// csharp-bid).

D128 inorm_nanBinary(D128 op1, D128 op2, D128 expected) {
    op1 = d128_canonicalized(op1);
    op2 = d128_canonicalized(op2);
    if (!(d128_isNaN(expected) && d128_isNaN(op1) && d128_isNaN(op2))) { return expected; }

    D128 intelChoice = d128_quieted(op1); // first NaN wins, quieted in place
    if (!d128_bitwiseEQ(expected, intelChoice)) { return expected; }

    // GDAS: sNaN-prefers, quieted in place (replicates propagateNAN).
    if (d128_isSignaling(op1)) { return d128_quieted(op1); }
    if (d128_isSignaling(op2)) { return d128_quieted(op2); }
    return d128_quieted(op1);
}

D128 inorm_nanTernary(D128 op1, D128 op2, D128 op3, D128 expected) {
    op1 = d128_canonicalized(op1);
    op2 = d128_canonicalized(op2);
    op3 = d128_canonicalized(op3);
    if (!d128_isNaN(expected)) { return expected; }
    bool anyNaN = d128_isNaN(op1) || d128_isNaN(op2) || d128_isNaN(op3);
    if (!anyNaN) { return expected; }

    // first-NaN-wins: SELECT the operand (default op3, then override bottom-up so
    // op1 wins), then quiet only the chosen one. Selecting before quieting
    // matters -- anyNaN guarantees the selected operand is a NaN, but op3 may be
    // finite, and d128_quieted requires a NaN input.
    D128 src = op3;
    if (d128_isNaN(op2)) { src = op2; }
    if (d128_isNaN(op1)) { src = op1; }
    D128 intelChoice = d128_quieted(src);
    if (!d128_bitwiseEQ(expected, intelChoice)) { return expected; }

    if (d128_isSignaling(op1)) { return d128_quieted(op1); }
    if (d128_isSignaling(op2)) { return d128_quieted(op2); }
    if (d128_isSignaling(op3)) { return d128_quieted(op3); }
    if (d128_isNaN(op1)) { return d128_quieted(op1); }
    if (d128_isNaN(op2)) { return d128_quieted(op2); }
    return d128_quieted(op3);
}

D128 inorm_number(D128 op1, D128 op2, D128 expected, bool isMax) {
    op1 = d128_canonicalized(op1);
    op2 = d128_canonicalized(op2);
    D128 zero = d128_fromInt64(0);
    bool xNaN = d128_isNaN(op1);
    bool yNaN = d128_isNaN(op2);

    if (xNaN != yNaN && d128_isNaN(expected)) {
        if (xNaN && d128_isSignaling(op1)) { return op2; }
        if (yNaN && d128_isSignaling(op2)) { return op1; }
    }

    if (!xNaN && !yNaN
        && cmp754Quiet(op1, op2) == CMP754_EQ
        && cmp754Quiet(op1, zero) != CMP754_EQ
        && !d128_bitwiseEQ(op1, op2)) {
        bool negative = cmp754Quiet(op1, zero) == CMP754_LT;
        bool wantLargerExponent = (isMax) ? !negative : negative;
        int64_t e1 = d128_quantumInt_ctxnull(op1, NULL);
        int64_t e2 = d128_quantumInt_ctxnull(op2, NULL);
        bool keepFirst = (wantLargerExponent) ? (e1 >= e2) : (e1 <= e2);
        return (keepFirst) ? op1 : op2;
    }

    return expected;
}

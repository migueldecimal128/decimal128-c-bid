// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaSiblings.h"

#include <stdio.h>

#include "Context.h"
#include "D128ArithAdd.h"
#include "D128ArithSub.h"
#include "D128ArithDiv.h"
#include "D128ArithFma.h"
#include "D128ArithMul.h"
#include "D128CtxMinMax.h"
#include "D128MinMax.h"
#include "Flags.h"
#include "RosettaCanonicalOp.h"
#include "RosettaDialect.h"
#include "RosettaDispatch.h"
#include "RosettaRender.h"

// Mirrors decimal128-swift RosettaSiblings. Collects up to two siblings for the
// op (a quiet form, or the _rnd form plus a _tte form under ties-to-even), then
// bit-compares each to the _ctx observed result.

int rsib_check(const RosettaCase *tc, D128 observed, char *detail, size_t detailSize) {
    // Decode-only ops (from_bid64/from_dpd64) have no _rnd/_tte sibling AND carry
    // a 16-hex decimal64 operand the generic decoder would misparse -- skip them
    // before decoding. d128_parse likewise has no sibling and its raw operand may
    // be a deliberately un-decodable string, so guard it here too.
    if (tc->canonicalOp == OP_d128_from_bid64 || tc->canonicalOp == OP_d128_from_dpd64
        || tc->canonicalOp == OP_d128_parse) {
        (void)observed;
        (void)detail;
        (void)detailSize;
        return 0;
    }
    // Re-decode operands on a throwaway context (no flag leak; r is the
    // operation rounding, decode is value-deterministic so the sink is unused).
    Flags fl = flags_make();
    Context ctx = context_make(ROUND_TIES_TO_EVEN, &fl);
    D128 x = rd_decodeOperand(tc->operands[0], tc->source, &ctx);
    D128 y = x;
    if (tc->numOperands > 1) { y = rd_decodeOperand(tc->operands[1], tc->source, &ctx); }
    D128 z = x;
    if (tc->numOperands > 2) { z = rd_decodeOperand(tc->operands[2], tc->source, &ctx); }
    Round r = rr_roundFromName(tc->rounding);
    bool tte = (r == ROUND_TIES_TO_EVEN);

    D128 sv[2];
    const char *sl[2];
    int sc = 0;
    switch (tc->canonicalOp) {
    case OP_d128_add_ctx:
        sv[sc] = d128_add_rnd(x, y, r); sl[sc] = "_rnd"; sc += 1;
        if (tte) { sv[sc] = d128_add_tte(x, y); sl[sc] = "_tte"; sc += 1; }
        break;
    case OP_d128_subtract_ctx:
        sv[sc] = d128_subtract_rnd(x, y, r); sl[sc] = "_rnd"; sc += 1;
        if (tte) { sv[sc] = d128_subtract_tte(x, y); sl[sc] = "_tte"; sc += 1; }
        break;
    case OP_d128_multiply_ctx:
        sv[sc] = d128_multiply_rnd(x, y, r); sl[sc] = "_rnd"; sc += 1;
        if (tte) { sv[sc] = d128_multiply_tte(x, y); sl[sc] = "_tte"; sc += 1; }
        break;
    case OP_d128_divide_ctx:
        sv[sc] = d128_divide_rnd(x, y, r); sl[sc] = "_rnd"; sc += 1;
        if (tte) { sv[sc] = d128_divide_tte(x, y); sl[sc] = "_tte"; sc += 1; }
        break;
    case OP_d128_fma_ctx:
        sv[sc] = d128_fma_rnd(x, y, z, r); sl[sc] = "_rnd"; sc += 1;
        if (tte) { sv[sc] = d128_fma_tte(x, y, z); sl[sc] = "_tte"; sc += 1; }
        break;
    case OP_d128_fms_ctx: {
        D128 c = rdisp_fmsAddend(z);
        sv[sc] = d128_fma_rnd(x, y, c, r); sl[sc] = "_rnd"; sc += 1;
        if (tte) { sv[sc] = d128_fma_tte(x, y, c); sl[sc] = "_tte"; sc += 1; }
        break;
    }
    case OP_d128_divideInteger_ctx:
        sv[sc] = d128_divideInteger(x, y); sl[sc] = "quiet"; sc += 1;
        break;
    case OP_d128_remainderNear_ctx:
        sv[sc] = d128_remainderNear(x, y); sl[sc] = "quiet"; sc += 1;
        break;
    case OP_d128_remainderTrunc_ctx:
        sv[sc] = d128_remainderTrunc(x, y); sl[sc] = "quiet"; sc += 1;
        break;
    case OP_d128_maximumNumber_ctx:
        sv[sc] = d128_maximumNumber(x, y); sl[sc] = "quiet"; sc += 1;
        break;
    case OP_d128_minimumNumber_ctx:
        sv[sc] = d128_minimumNumber(x, y); sl[sc] = "quiet"; sc += 1;
        break;
    case OP_d128_maximumMagnitudeNumber_ctx:
        sv[sc] = d128_maximumMagnitudeNumber(x, y); sl[sc] = "quiet"; sc += 1;
        break;
    case OP_d128_minimumMagnitudeNumber_ctx:
        sv[sc] = d128_minimumMagnitudeNumber(x, y); sl[sc] = "quiet"; sc += 1;
        break;
    case OP_d128_minimum_ctx:
        sv[sc] = d128_minimum(x, y); sl[sc] = "quiet"; sc += 1;
        break;
    case OP_d128_maximum_ctx:
        sv[sc] = d128_maximum(x, y); sl[sc] = "quiet"; sc += 1;
        break;
    case OP_d128_minimumMagnitude_ctx:
        sv[sc] = d128_minimumMagnitude(x, y); sl[sc] = "quiet"; sc += 1;
        break;
    case OP_d128_maximumMagnitude_ctx:
        sv[sc] = d128_maximumMagnitude(x, y); sl[sc] = "quiet"; sc += 1;
        break;
    default:
        return 0; // no siblings
    }

    int fails = 0;
    int i = 0;
    while (i < sc) {
        if (!d128_bitwiseEQ(sv[i], observed)) {
            if (fails == 0 && detailSize > 0) {
                snprintf(detail, detailSize, "%s != _ctx (%s): %s",
                         sl[i], op_name(tc->canonicalOp), tc->text);
            }
            fails += 1;
        }
        i += 1;
    }
    return fails;
}

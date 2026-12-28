// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128ARITHDIV_H
#define DECIMAL128C_CORE_D128ARITHDIV_H

#include <stddef.h> // NULL

#include "Compiler.h" // PRIM_ALWAYS_INLINE
#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754 divide, divideInteger, and remainderTrunc / remainderNear.
// `d128_divide_rnd_ctxnull` is the general divide body; the `_tte`, `_rnd` and `_ctx`
// forms fold in rounding/context. divideInteger and the remainders never round: the
// result is exact or NaN.

D128 d128_divide_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
D128 d128_divide_tte(D128 x, D128 y);
D128 d128_divide_ctx(D128 x, D128 y, Context *ctx);

// A caller whose rounding direction is a variable: ties to even takes
// d128_divide_tte's word paths, every other direction the general body.
PRIM_ALWAYS_INLINE D128 d128_divide_rnd(D128 x, D128 y, Round rnd) {
    if (rnd == ROUND_TIES_TO_EVEN) {
        return d128_divide_tte(x, y);
    }
    return d128_divide_rnd_ctxnull(x, y, rnd, NULL);
}

// divideInteger never rounds -- `trunc(x/y)` is exact (or NaN/Inf), so there
// is no `_rnd`/`_tte` rung. `_ctxnull` is the general body; `_ctx` forwards
// with a flag sink, and the bare form forwards with none. Mirrors remainder.
D128 d128_divideInteger(D128 x, D128 y);
D128 d128_divideInteger_ctx(D128 x, D128 y, Context *ctx);
D128 d128_divideInteger_ctxnull(D128 x, D128 y, Context *ctxnull);

D128 d128_remainderTrunc(D128 x, D128 y);
D128 d128_remainderTrunc_ctx(D128 x, D128 y, Context *ctx);
D128 d128_remainderTrunc_ctxnull(D128 x, D128 y, Context *ctxnull);

D128 d128_remainderNear(D128 x, D128 y);
D128 d128_remainderNear_ctx(D128 x, D128 y, Context *ctx);
D128 d128_remainderNear_ctxnull(D128 x, D128 y, Context *ctxnull);

#endif

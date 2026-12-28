// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128LOG_H
#define DECIMAL128C_CORE_D128LOG_H

// Natural log, base-2 log and base-10 log. A finite x above zero is computed in fixed point
// (FixedPointElementary.c, decimal128-c-libbid's method), which decides nearly every
// result, or else in multiple precision to as many digits as the rounding needs
// (MultiPrecisionElementary.c, Go's math/decimal method), then rounded once: correctly
// rounded in every rounding direction.

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 9.2 log(x), the natural logarithm, correctly rounded.
D128 d128_log_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_log_tte(D128 x);
D128 d128_log_rnd(D128 x, Round rnd);
D128 d128_log_ctx(D128 x, Context *ctx);

// IEEE 754-2019 Section 9.2 log2(x), correctly rounded: exact (k) for x = 2^k.
D128 d128_log2_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_log2_tte(D128 x);
D128 d128_log2_rnd(D128 x, Round rnd);
D128 d128_log2_ctx(D128 x, Context *ctx);

D128 d128_log10_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_log10_tte(D128 x);
D128 d128_log10_rnd(D128 x, Round rnd);
D128 d128_log10_ctx(D128 x, Context *ctx);

// True iff x is exactly an integer power of ten (1 * 10^n) -- log10's fast path,
// and log10p1's RP rule.
bool isExactPowerOf10(D128 x);

#endif

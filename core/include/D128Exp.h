// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128EXP_H
#define DECIMAL128C_CORE_D128EXP_H

// exp(x) = e^x, exp2(x) = 2^x and exp10(x) = 10^x. A finite non-zero x is computed in fixed point
// (FixedPointElementary.c, decimal128-c-libbid's method), which decides nearly every
// result, or else in multiple precision to as many digits as the rounding needs
// (MultiPrecisionElementary.c, Go's math/decimal method), then rounded once: correctly
// rounded in every rounding direction.
// exp10 of an integer is exact; exp2 of an integer n is pown(2, n), exact when 34 digits
// hold it; any other non-special result is irrational, hence inexact.

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 9.2 exp(x) = e^x, correctly rounded. A non-special result
// is irrational, hence always inexact.
D128 d128_exp_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_exp_tte(D128 x);
D128 d128_exp_rnd(D128 x, Round rnd);
D128 d128_exp_ctx(D128 x, Context *ctx);

// IEEE 754-2019 Section 9.2 exp2(x) = 2^x, correctly rounded.
D128 d128_exp2_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_exp2_tte(D128 x);
D128 d128_exp2_rnd(D128 x, Round rnd);
D128 d128_exp2_ctx(D128 x, Context *ctx);

D128 d128_exp10_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_exp10_tte(D128 x);
D128 d128_exp10_rnd(D128 x, Round rnd);
D128 d128_exp10_ctx(D128 x, Context *ctx);

#endif

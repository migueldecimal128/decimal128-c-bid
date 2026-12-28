// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128RSQRT_H
#define DECIMAL128C_CORE_D128RSQRT_H

// IEEE 754-2019 Section 9.2 rSqrt(x) = 1/sqrt(x), correctly rounded in every rounding direction,
// in whole numbers as squareRoot is. An exact result takes the preferred exponent
// -floor(Q(x)/2). rSqrt(+-0) is +-inf with divideByZero; rSqrt(+inf) is +0.

#include "Context.h"
#include "D128.h"
#include "Round.h"

D128 d128_rSqrt_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_rSqrt_tte(D128 x);
D128 d128_rSqrt_rnd(D128 x, Round rnd);
D128 d128_rSqrt_ctx(D128 x, Context *ctx);

#endif

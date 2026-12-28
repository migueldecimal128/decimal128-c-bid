// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128HYPOT_H
#define DECIMAL128C_CORE_D128HYPOT_H

// IEEE 754-2019 Section 9.2 hypot(x, y) = sqrt(x^2 + y^2), correctly rounded in every rounding
// direction (decimal128-c-libbid's method: the exact whole-number root of the exact sum of
// squares). An exact result takes the preferred exponent min(Q(x), Q(y)).

#include "Context.h"
#include "D128.h"
#include "Round.h"

D128 d128_hypot_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
D128 d128_hypot_tte(D128 x, D128 y);
D128 d128_hypot_rnd(D128 x, D128 y, Round rnd);
D128 d128_hypot_ctx(D128 x, D128 y, Context *ctx);

#endif

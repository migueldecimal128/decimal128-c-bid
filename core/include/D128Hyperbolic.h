// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128HYPERBOLIC_H
#define DECIMAL128C_CORE_D128HYPERBOLIC_H

// IEEE 754-2019 Section 9.2 sinh, cosh, tanh, asinh, acosh and atanh, correctly rounded in every
// rounding direction. Each result is inexact except at the 9.2.1 values (0, 1, infinities); an
// exact zero takes the preferred exponent 0 (9.2.2).

#include "Context.h"
#include "D128.h"
#include "Round.h"

D128 d128_sinh_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_sinh_tte(D128 x);
D128 d128_sinh_rnd(D128 x, Round rnd);
D128 d128_sinh_ctx(D128 x, Context *ctx);

D128 d128_cosh_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_cosh_tte(D128 x);
D128 d128_cosh_rnd(D128 x, Round rnd);
D128 d128_cosh_ctx(D128 x, Context *ctx);

D128 d128_tanh_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_tanh_tte(D128 x);
D128 d128_tanh_rnd(D128 x, Round rnd);
D128 d128_tanh_ctx(D128 x, Context *ctx);

D128 d128_asinh_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_asinh_tte(D128 x);
D128 d128_asinh_rnd(D128 x, Round rnd);
D128 d128_asinh_ctx(D128 x, Context *ctx);

D128 d128_acosh_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_acosh_tte(D128 x);
D128 d128_acosh_rnd(D128 x, Round rnd);
D128 d128_acosh_ctx(D128 x, Context *ctx);

D128 d128_atanh_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_atanh_tte(D128 x);
D128 d128_atanh_rnd(D128 x, Round rnd);
D128 d128_atanh_ctx(D128 x, Context *ctx);

#endif

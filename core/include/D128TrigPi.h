// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128TRIGPI_H
#define DECIMAL128C_CORE_D128TRIGPI_H

// IEEE 754-2019 Section 9.2 sinPi, cosPi and tanPi: sin, cos and tan of pi x, x in
// half-revolutions, correctly rounded in every rounding direction. The exact results are the zeros
// and poles of 9.2.1 and the values 1 and -1, with the preferred exponent 0 (9.2.2). Every other
// result is inexact: for a rational x, sin pi x is rational only at 0, +-1/2 and +-1 (Niven), and
// +-1/2 needs an x of the form n + 1/6, which is not a decimal; tan pi x likewise only at 0 and +-1.

#include "Context.h"
#include "D128.h"
#include "Round.h"

D128 d128_sinPi_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_sinPi_tte(D128 x);
D128 d128_sinPi_rnd(D128 x, Round rnd);
D128 d128_sinPi_ctx(D128 x, Context *ctx);

D128 d128_cosPi_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_cosPi_tte(D128 x);
D128 d128_cosPi_rnd(D128 x, Round rnd);
D128 d128_cosPi_ctx(D128 x, Context *ctx);

D128 d128_tanPi_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_tanPi_tte(D128 x);
D128 d128_tanPi_rnd(D128 x, Round rnd);
D128 d128_tanPi_ctx(D128 x, Context *ctx);

#endif

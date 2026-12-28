// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128POWR_H
#define DECIMAL128C_CORE_D128POWR_H

// IEEE 754-2019 Section 9.2 powr(x, y) = x^y as exp(y log(x)): no negative x, and its own special
// cases (9.2.1); otherwise pow, correctly rounded in every rounding direction, an exact result
// with the preferred exponent floor(y Q(x)).

#include "Context.h"
#include "D128.h"
#include "Round.h"

D128 d128_powr_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
D128 d128_powr_tte(D128 x, D128 y);
D128 d128_powr_rnd(D128 x, D128 y, Round rnd);
D128 d128_powr_ctx(D128 x, D128 y, Context *ctx);

#endif

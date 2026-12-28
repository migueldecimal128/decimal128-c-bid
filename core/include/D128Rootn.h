// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128ROOTN_H
#define DECIMAL128C_CORE_D128ROOTN_H

// IEEE 754-2019 Section 9.2 rootn(x, n) = x^(1/n) for integer n != 0. n = 1 is x,
// n = 2 a square root and n = -1 a reciprocal; any other n is computed in multiple precision to as many digits as the rounding needs
// (MultiPrecisionElementary.c, Go's math/decimal method), then rounded once:
// correctly rounded in every rounding direction.
// An exact root takes the preferred exponent floor(Q(x) / n).

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 9.2 rootn(x, n) = x^(1/n) for integer n != 0, correctly
// rounded.
D128 d128_rootn_rnd_ctxnull(D128 x, int n, Round rounding, Context *ctxnull);
D128 d128_rootn_tte(D128 x, int n);
D128 d128_rootn_rnd(D128 x, int n, Round rnd);
D128 d128_rootn_ctx(D128 x, int n, Context *ctx);

#endif

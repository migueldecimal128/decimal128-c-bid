// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128POW_H
#define DECIMAL128C_CORE_D128POW_H

// IEEE 754-2019 Section 9.2 pow(x, y): x raised to a decimal power. Integer exponents
// in int32_t delegate to d128_pown; a larger integer y keeps x's sign iff y is odd
// (powHugeIntegerY). A finite non-zero x^y takes the fixed-point path first
// (D128PowFixedPoint.c), which decides nearly every inexact result; the rest, and the
// exact results, are computed in multiple precision to as many digits as the rounding needs
// (MultiPrecisionElementary.c, Go's math/decimal method), then rounded once:
// correctly rounded in every rounding direction.
// An exact result takes the GDAS preferred exponent floor(y * Q(x)), an inexact one
// keeps all 34 digits (IEEE 754-2019 Section 5.2).

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 9.2 pow(x, y): x raised to a decimal power. An integer
// y delegates to pown (or, beyond 32 bits, to powHugeIntegerY); the
// finite-nonzero core is correctly rounded, and an exact result takes the GDAS
// preferred exponent floor(y * Q(x)).
D128 d128_pow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
D128 d128_pow_tte(D128 x, D128 y);
D128 d128_pow_rnd(D128 x, D128 y, Round rnd);
D128 d128_pow_ctx(D128 x, D128 y, Context *ctx);

// True iff x is an exact integer (a finite value with no fractional part).
bool d128_isExactIntegral(D128 x);

#endif

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128COMPOUND_H
#define DECIMAL128C_CORE_D128COMPOUND_H

// IEEE 754-2019 Section 9.2 compound(x, n) = (1+x)^n for x >= -1 and integer n, as
// Go's math/decimal Compound computes it: the special cases and the exact powers
// decided from the coefficients, the rest computed in multiple precision
// (MultiPrecisionElementary.c) and rounded once. x = -1 to a negative power is a
// division by zero, and x below -1 an invalid operation.

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 9.2 compound(x, n) = (1 + x)^n for x >= -1 and integer
// n, correctly rounded.
D128 d128_compound_rnd_ctxnull(D128 x, int n, Round rounding, Context *ctxnull);
D128 d128_compound_tte(D128 x, int n);
D128 d128_compound_rnd(D128 x, int n, Round rnd);
D128 d128_compound_ctx(D128 x, int n, Context *ctx);

#endif

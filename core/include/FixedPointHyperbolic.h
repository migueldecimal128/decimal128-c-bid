// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_FIXEDPOINTHYPERBOLIC_H
#define DECIMAL128C_CORE_FIXEDPOINTHYPERBOLIC_H

// sinh, cosh and tanh on the fixed-point e^x of FixedPointExpLog.h (expCore), asinh, acosh and
// atanh on its ln(1 + v) (lnCore), with short series near 0 and a 4-word binary floating point
// (WidePrecisionArithmeticBody.h) between them. Like FixedPointElementary.h's functions, each
// returns true with the correctly rounded result in *out and its flags in ctxnull when its error
// bound decides the rounding, and false, with no result and no flags, when it does not; the
// caller then takes the wide-precision kernel (WidePrecisionKernel.h).

#include <stdbool.h>

#include "Context.h"
#include "D128.h"
#include "FixedPointExpLog.h"    // u128
#include "Round.h"
#include "WidePrecisionKernel.h" // WideHyperbolic

// fn of x = (-1)^neg c 10^q, for the x that widePrecisionHyperbolic takes and with |x| at least
// 10^-20 (D128Hyperbolic.c nudges smaller ones); tanh's |x| is below 100.
bool fixedPointHyperbolic(WideHyperbolic fn, bool neg, u128 c, int q, Round rounding, Context *ctxnull, D128 *out);

#endif

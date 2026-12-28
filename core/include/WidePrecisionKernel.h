// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_WIDEPRECISIONKERNEL_H
#define DECIMAL128C_CORE_WIDEPRECISIONKERNEL_H

// The wide-precision kernel: binary floating point of 6, then 12, 64-bit words, for the results
// the fixed-point paths cannot decide. Slow, simple and right: ported from decimal128-c-libbid
// 648b420 (src/bid_wide.c, src/bid_wide_impl.h), which checks it against a 20,000-bit oracle.

#include <stdbool.h>

#include "Context.h"
#include "D128.h"
#include "FixedPointExpLog.h" // u128
#include "Round.h"

typedef enum { WIDE_SINH, WIDE_COSH, WIDE_TANH, WIDE_ASINH, WIDE_ACOSH, WIDE_ATANH } WideHyperbolic;

// The half-revolution kernels: sin, cos, tan and cot of pi g, for g in (0, 1/4] after the exact
// reduction of D128TrigPi.c.
typedef enum { WIDE_SIN_PI, WIDE_COS_PI, WIDE_TAN_PI, WIDE_COT_PI } WideTrigPi;

typedef enum { WIDE_SIN, WIDE_COS, WIDE_TAN } WideTrig;

// fn of x = (-1)^neg c 10^q, correctly rounded, with every flag. |x| below 10^5 for sinh and
// cosh; not 0, and inside the domain (acosh: x > 1; atanh: |x| < 1); not an exact result.
D128 widePrecisionHyperbolic(WideHyperbolic fn, bool neg, u128 c, int q, Round rounding, Context *ctxnull);

// fn of pi g, g = n 10^-k / 2^a (n nonzero, k at least 1, a 0 or 1) in (0, 1/4], with the sign
// neg, correctly rounded, with every flag. Never an exact result (D128TrigPi.c takes those), and for
// cos, g at least 10^-18 (D128TrigPi.c nudges 1 below that).
D128 widePrecisionTrigPi(WideTrigPi fn, bool neg, u128 n, int k, int a, Round rounding, Context *ctxnull);

// sin, cos or tan of x = (-1)^xneg c 10^q, c nonzero and |x| at least 10^-21, correctly rounded,
// with every flag.
D128 widePrecisionTrig(WideTrig fn, bool xneg, u128 c, int q, Round rounding, Context *ctxnull);

typedef enum { WIDE_ATAN2, WIDE_ASIN, WIDE_ACOS } WideArc;

// The angle of the point (x, y), x = (-1)^left xc 10^xq and y = yc 10^yq, in radians, or in
// half-revolutions if pi, with the sign neg, correctly rounded, with every flag: atan2 (atan is
// atan2(y, 1)); for asin, y = c 10^q is the argument and x the root of 1 - y^2; for acos, x is
// |argument| and y the root of 1 - x^2. Not both of x and y are 0; asin and acos of an argument
// below 1 in magnitude; never an exact result.
D128 widePrecisionAngle(WideArc fn, bool pi, bool neg, bool left, u128 yc, int yq, u128 xc, int xq, Round rounding,
                        Context *ctxnull);

#endif

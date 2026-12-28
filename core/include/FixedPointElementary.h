// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_FIXEDPOINTELEMENTARY_H
#define DECIMAL128C_CORE_FIXEDPOINTELEMENTARY_H

// exp, exp2, exp10, e^x - 1, 2^x - 1, 10^x - 1, ln, log2, log10 and ln(1 + x) in its three bases in fixed
// point, decimal128-c-libbid's method (src/bid128_exp.c and src/bid128_log.c): e^x as
// 10^k e^r with e^r from tables and a short series in 192 bits, ln x as k ln 10 + e ln 2 +
// ln(1 + v) from tables and a short series in 256 bits. The error is far below a unit in
// the last place, so it decides the rounding of nearly every result.
//
// Each returns true, with the correctly rounded result in *out and its flags (inexact) in
// ctxnull, when the fixed-point value decides the rounding. It returns false, with no
// result and no flags, when it does not: an exact result (which takes the preferred
// exponent), one within the error of half way between two decimal128 values, or an input
// outside the range it covers (near the ends of the exponent range, or so near 0 or 1 that
// the result is a short number nudged). The caller then computes the result in multiple
// precision (MultiPrecisionElementary.c), as before.

#include <stdbool.h>

#include "Context.h"
#include "D128.h"
#include "FixedPointExpLog.h" // u128
#include "Round.h"

// The bases of the logarithms. They are the values D128LogP1ExpM1.c's LOGP1_BASE_* use.
#define FIXED_POINT_BASE_E 0
#define FIXED_POINT_BASE_2 2
#define FIXED_POINT_BASE_10 10

// e^x for a finite nonzero x.
bool fixedPointExp(D128 x, Round rounding, Context *ctxnull, D128 *out);

// 10^x for a finite nonzero x. A whole x gives its exact power of ten, with the preferred
// exponent 0 (IEEE 754-2019 9.2.2) or as near to it as 34 digits allow.
bool fixedPointExp10(D128 x, Round rounding, Context *ctxnull, D128 *out);

// 2^x for a finite nonzero x that is not a whole number (the caller takes those: 2^n is pown).
bool fixedPointExp2(D128 x, Round rounding, Context *ctxnull, D128 *out);

// base^x - 1, for base FIXED_POINT_BASE_E, _2 or _10, for a finite nonzero x.
bool fixedPointExpMinusOne(D128 x, int base, Round rounding, Context *ctxnull, D128 *out);

// The log of x in base FIXED_POINT_BASE_*, for a finite x above zero.
bool fixedPointLog(D128 x, int base, Round rounding, Context *ctxnull, D128 *out);

// The log of 1 + x in base FIXED_POINT_BASE_*, for a finite nonzero x above -1.
bool fixedPointLogOnePlus(D128 x, int base, Round rounding, Context *ctxnull, D128 *out);

// m / 2^sh (m has n words, at most 9, sh at least 192) as its 34 digits z * 10^(*guess - 33),
// *guess being the power of ten of the first digit, tried and corrected up to three times, and
// whether the fraction after z is above a half. False when the fraction is within 2^-window
// (window at most 256) of 0 or of a half, so that an error below that might change the rounding.
bool fixedDecimal(const uint64_t *m, int n, int sh, int *guess, int window, u128 *zOut, bool *aboveHalf);

// z * 10^e10 and a fraction after it that is neither 0 nor a half, rounded.
D128 roundFixed(bool neg, u128 z, bool aboveHalf, int e10, Round rounding, Context *ctxnull);

// A result very slightly above (or, when !above, below) c * 10^q in magnitude, c nonzero, by less
// than a tenth of a unit in the 34th digit, rounded (inexact): for an f(x) that differs from x, or
// from 1, by far less than that.
D128 fixedNudge(bool neg, u128 c, int q, bool above, Round rounding, Context *ctxnull);

#endif

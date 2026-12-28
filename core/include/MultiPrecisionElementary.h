// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_MULTIPRECISIONELEMENTARY_H
#define DECIMAL128C_CORE_MULTIPRECISIONELEMENTARY_H

// A small multiple-precision binary floating-point arithmetic, and the
// correctly rounded evaluation built on it: a port of Go's math/decimal
// (internal/decimal mp.go and elementary.go), so that exp, log, log10, rootn,
// pow, pown and compound give Go's results bit for bit. exp10, ln(1 + x),
// log2(1 + x), log10(1 + x), e^x - 1 and 10^x - 1, which Go did not have when
// this was ported, use the same evaluation; exp2, log2 and 2^x - 1 are ported
// from Go's later expBaseDec, log2Dec and expm1Dec.
//
// Every operation takes its precision n, in 64-bit words, and truncates its
// result toward zero to n words. An evaluation computes its value at 3 words,
// takes 37 digits (the format's 34 and 3 more), and redoes it at twice the
// precision if an error of the evaluation could change those digits (Ziv's
// strategy). Internal to the core.

#include <stdbool.h>
#include <stdint.h>

#include "Context.h"
#include "D128.h"
#include "Round.h"

// An unsigned 128-bit integer (Go's bid.Uint128).
typedef struct {
    uint64_t lo, hi;
} UnsignedInt128;

// The kinds of an UnpackedDecimal, as Go's bid.Kind.
typedef enum { UNPACKED_FINITE = 0, UNPACKED_INFINITY = 1, UNPACKED_NAN = 2 } UnpackedKind;

// An unpacked decimal (Go's dec): a finite one is (-1)^negative * coefficient *
// 10^exponent.
typedef struct {
    UnpackedKind kind;
    bool negative;
    UnsignedInt128 coefficient;
    int exponent;
} UnpackedDecimal;

// A value to be rounded (Go's result): for a finite one, (-1)^negative *
// (coefficient + f) * 10^exponent, with f zero unless sticky is set, and then
// strictly between 0 and 1.
typedef struct {
    UnpackedDecimal value;
    bool sticky;
} UnroundedResult;

// The most words divideWordStrings takes in its dividend or its divisor.
#define WORD_STRING_MAX_WORDS 24

// divideWordStrings sets quotient to floor(dividend / divisor), where both are
// unsigned integers stored as words, least significant first, and returns
// whether the remainder is nonzero. divisor's top word is not zero, divisorCount
// <= dividendCount <= WORD_STRING_MAX_WORDS, and quotient has room for
// dividendCount - divisorCount + 2 words, the top ones zero.
bool divideWordStrings(uint64_t *quotient, const uint64_t *dividend, int dividendCount,
                       const uint64_t *divisor, int divisorCount);

// pown(x, n) = x^n for decimal128 (Go's pownDec): x is the unpacked operand,
// not a NaN unless n is 0.
UnroundedResult multiPrecisionPown128(UnpackedDecimal x, int64_t n);

// compound(x, n) = (1+x)^n for decimal128 (Go's compoundDec): x is the
// unpacked operand, not a NaN unless n is 0.
UnroundedResult multiPrecisionCompound128(UnpackedDecimal x, int64_t n);

// The functions below take finite operands; the callers have taken the special
// values. Each says what else it needs.

// exp(x) = e^x (Go's expDec), x not zero.
UnroundedResult multiPrecisionExp128(UnpackedDecimal x);
// exp10(x) = 10^x, x not zero and |x| < 10^6: an integer x gives 1 * 10^x exactly.
UnroundedResult multiPrecisionExp10_128(UnpackedDecimal x);
// ln(x), or log10(x) when base10 (Go's logDec), x above zero.
UnroundedResult multiPrecisionLog128(UnpackedDecimal x, bool base10);
// exp2(x) = 2^x, x not a whole number and |x| < 10^6 (whole numbers are pown).
UnroundedResult multiPrecisionExp2_128(UnpackedDecimal x);
// log2(x) (Go's log2Dec), x above zero: a power of two gives its exponent exactly.
UnroundedResult multiPrecisionLog2_128(UnpackedDecimal x);
// ln(1 + x), log2(1 + x) or log10(1 + x), for base 0, 2 or 10; x above -1 and not zero.
UnroundedResult multiPrecisionLogOnePlus128(UnpackedDecimal x, int base);
// e^x - 1, 2^x - 1 or 10^x - 1, for base 0, 2 or 10; x not zero and |x| < 10^6.
UnroundedResult multiPrecisionExpMinusOne128(UnpackedDecimal x, int base);
// rootn(x, n), the nth root (Go's rootnDec); x not zero, n not zero, x above zero unless n is odd.
UnroundedResult multiPrecisionRootn128(UnpackedDecimal x, int64_t n);
// pow(x, y) = x^y (Go's powDec); x and y not zero, x above zero unless y is an integer. An integer
// y within +-2^62 goes to pown, as in Go.
UnroundedResult multiPrecisionPow128(UnpackedDecimal x, UnpackedDecimal y);

// floor(y * q), the preferred exponent of an exact pow(x, y) or powr(x, y) for q = Q(x) (IEEE
// 754-2019 9.2.2), for a finite y; beyond +-2^24 it is +-2^24 or so, past every exponent.
int64_t multiPrecisionPreferredPowerExponent(UnpackedDecimal y, int q);

// unpackedFromD128 returns the finite or infinite x unpacked.
UnpackedDecimal unpackedFromD128(D128 x);
// roundUnroundedResult_ctxnull rounds a finite r into decimal128 with the rounding
// direction, raising inexact, overflow and underflow as they apply. r carries 37
// digits and sticky when inexact, so the rounding drops at least three digits and the
// fraction below the last only breaks a tie among them.
D128 roundUnroundedResult_ctxnull(UnroundedResult r, Round rounding, Context *ctxnull);

#endif

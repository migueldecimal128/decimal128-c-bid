// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128ARITHCOMPARE_H
#define DECIMAL128C_CORE_D128ARITHCOMPARE_H

#include <stdbool.h>

#include "Comparison754.h"
#include "Context.h"
#include "Compiler.h"    // PRIM_ALWAYS_INLINE
#include "D128.h"
#include "FinalizeTte.h" // mul64

// IEEE 754-2019 Section 5.6.1 comparison: the quiet and signaling tri-state cores over
// Comparison754, the Int boundary shims (`d128_comparePartial`,
// `d128_comparePartialSignaling`), the FNZ magnitude compare `cmpMagFnzFnz` (shared
// with the other operations) with its binary-exponent bracket pre-check, and the
// Boolean comparison predicates, each in a quiet and a `_ctx` form. NaN operands yield
// UNORDERED; the quiet cores signal invalid only on sNaN, the signaling cores on any
// NaN.

// IEEE 754 quiet compare core. NaN operands yield `.unordered`.
// Signaling NaNs do not signal under `Quiet` (flags discarded).
Comparison754 comparePartialQuiet754(D128 x, D128 y);
// IEEE 754 signaling compare core. Same as `comparePartialQuiet754` but signals
// invalid on any NaN (quiet or signaling). Under `Quiet`, signaling is a no-op.
Comparison754 comparePartialSignaling754(D128 x, D128 y);
Comparison754 comparePartialQuiet754_ctx(D128 x, D128 y, Context *ctx);
Comparison754 comparePartialSignaling754_ctx(D128 x, D128 y, Context *ctx);

// Magnitude compare of two finite-nonzero values: -1 / 0 / +1. Shared with the
// add and subtract cores.
int cmpMagFnzFnz(D128 x, D128 y);

// d128_comparePartial and d128_comparePartialSignaling, and the Boolean predicates
// without a context, are inline: see the end of this file.
int d128_comparePartial_ctx(D128 x, D128 y, Context *ctx);
int d128_comparePartialSignaling_ctx(D128 x, D128 y, Context *ctx);

// Quiet Boolean predicates (ctx-aware).

bool d128_isEqual_ctx(D128 x, D128 y, Context *ctx);
bool d128_isNotEqual_ctx(D128 x, D128 y, Context *ctx);
bool d128_isLess_ctx(D128 x, D128 y, Context *ctx);
bool d128_isLessEqual_ctx(D128 x, D128 y, Context *ctx);
bool d128_isGreater_ctx(D128 x, D128 y, Context *ctx);
bool d128_isGreaterEqual_ctx(D128 x, D128 y, Context *ctx);
bool d128_isUnordered_ctx(D128 x, D128 y, Context *ctx);
bool d128_isOrdered_ctx(D128 x, D128 y, Context *ctx);
bool d128_isNotGreater_ctx(D128 x, D128 y, Context *ctx);
bool d128_isNotLess_ctx(D128 x, D128 y, Context *ctx);
bool d128_isGreaterUnordered_ctx(D128 x, D128 y, Context *ctx);
bool d128_isLessUnordered_ctx(D128 x, D128 y, Context *ctx);

// Signaling Boolean predicates (ctx-aware).

bool d128_isEqualSignaling_ctx(D128 x, D128 y, Context *ctx);
bool d128_isNotEqualSignaling_ctx(D128 x, D128 y, Context *ctx);
bool d128_isLessSignaling_ctx(D128 x, D128 y, Context *ctx);
bool d128_isLessEqualSignaling_ctx(D128 x, D128 y, Context *ctx);
bool d128_isGreaterSignaling_ctx(D128 x, D128 y, Context *ctx);
bool d128_isGreaterEqualSignaling_ctx(D128 x, D128 y, Context *ctx);
bool d128_isUnorderedSignaling_ctx(D128 x, D128 y, Context *ctx);
bool d128_isOrderedSignaling_ctx(D128 x, D128 y, Context *ctx);
bool d128_isNotGreaterSignaling_ctx(D128 x, D128 y, Context *ctx);
bool d128_isNotLessSignaling_ctx(D128 x, D128 y, Context *ctx);
bool d128_isGreaterUnorderedSignaling_ctx(D128 x, D128 y, Context *ctx);
bool d128_isLessUnorderedSignaling_ctx(D128 x, D128 y, Context *ctx);

// MARK: - One-word operands

// Whether x and y have equal Case A high words that hold no coefficient bits (the
// test of d128_add_tte's inline entry): canonical finite, one-word, the same sign
// and exponent.
PRIM_ALWAYS_INLINE bool d128_sameHighWordOneWord(D128 x, D128 y) {
    uint64_t xh = (uint64_t)d128_rawHi64(x);
    return ((xh ^ (uint64_t)d128_rawHi64(y)) | (xh << (64 - D128_HI64_COEFF_BITS))
            | d128_hi64SpecialTerm((int64_t)xh)) == 0;
}

// -1, 0 or 1 for x and y that pass d128_sameHighWordOneWord: the coefficients compare
// as they are, reversed for a negative sign (two zeros of one sign are equal).
PRIM_ALWAYS_INLINE int d128_compareSameHighWord(D128 x, D128 y) {
    uint64_t xCoefficient = (uint64_t)d128_coeffLo64(x), yCoefficient = (uint64_t)d128_coeffLo64(y);
    int order = (int)(xCoefficient > yCoefficient) - (int)(xCoefficient < yCoefficient);
    int negative = (int)(((uint64_t)d128_rawHi64(x) >> D128_HI64_SIGN_SHIFT) & 1);
    return (order ^ -negative) + negative;
}

// Whether x and y are both canonical finite with one-word coefficients: Case A high
// words that hold only the exponent and the sign.
PRIM_ALWAYS_INLINE bool d128_bothOneWord(D128 x, D128 y) {
    return ((((uint64_t)d128_rawHi64(x) | (uint64_t)d128_rawHi64(y)) & (uint64_t)D128_HI64_COEFF_MASK)
            | d128_hi64SpecialTerm(d128_rawHi64(x)) | d128_hi64SpecialTerm(d128_rawHi64(y))) == 0;
}

// d128_compareOneWord (Go's ubdCmpWord) returns -1, 0 or 1 as x is below, equal to
// or above y, for x and y that pass d128_bothOneWord. The coefficient of the operand
// with the larger exponent is scaled by 10^gap, gap capped at 19 (a larger gap with a
// nonzero coefficient decides by itself), and compared with the other after one
// 64-by-64-bit multiply; the result is chosen without branches. Inline in the
// out-of-line cores (D128ArithCompare.c), not at the entries' call sites.
PRIM_ALWAYS_INLINE int d128_compareOneWord(D128 x, D128 y) {
    uint64_t xCoefficient = (uint64_t)d128_coeffLo64(x), yCoefficient = (uint64_t)d128_coeffLo64(y);
    // The sign that counts: a zero is not negative.
    int64_t xNegative = (int64_t)(((uint64_t)d128_rawHi64(x) >> D128_HI64_SIGN_SHIFT) & ((xCoefficient | -xCoefficient) >> 63) & 1);
    int64_t yNegative = (int64_t)(((uint64_t)d128_rawHi64(y) >> D128_HI64_SIGN_SHIFT) & ((yCoefficient | -yCoefficient) >> 63) & 1);
    int64_t gap = d128_hi64QExp(d128_rawHi64(x)) - d128_hi64QExp(d128_rawHi64(y));
    int64_t swapped = gap >> 63; // all ones if x has the smaller exponent, and y is scaled
    uint64_t difference = (xCoefficient ^ yCoefficient) & (uint64_t)swapped;
    uint64_t scaled = xCoefficient ^ difference, other = yCoefficient ^ difference;
    uint64_t gapMagnitude = (uint64_t)((gap ^ swapped) - swapped);
    uint64_t low;
    uint64_t high = mul64(scaled, pow10_64((int)(gapMagnitude < 19 ? gapMagnitude : 19)), &low);
    uint64_t far = ((uint64_t)(INT64_C(19) - (int64_t)gapMagnitude) >> 63) & ((scaled | -scaled) >> 63);
    int64_t below = (int64_t)(low < other), above = (int64_t)(other < low);
    int64_t beyond = (int64_t)(((high | -high) >> 63) | far);
    int64_t order = (above | beyond) - (below & ~beyond);
    order = (order ^ swapped) - swapped;      // reversed if the operands were swapped
    order = (order ^ -xNegative) + xNegative; // reversed for a negative x
    int64_t signOrder = yNegative - xNegative; // the order when the signs differ
    int64_t signsDiffer = -(signOrder & 1);
    return (int)((order & ~signsDiffer) | (signOrder & signsDiffer));
}

// The entries without a context, split as add is: inline, the same sign and exponent
// with one-word coefficients, then any other pair of one-word coefficients
// (d128_compareOneWord); every other pair calls the out-of-line general compare. Taking
// the second one-word case inline keeps POWER9 from paying a call for it (taxi_trips,
// tax_preparation); the out-of-line core still handles it for its other callers.
PRIM_ALWAYS_INLINE Comparison754 comparePartialQuiet754WithWordPath(D128 x, D128 y) {
    if (d128_sameHighWordOneWord(x, y)) {
        return (Comparison754)(d128_compareSameHighWord(x, y) + 1); // CMP754_LT, _EQ or _GT
    }
    if (d128_bothOneWord(x, y)) {
        return (Comparison754)(d128_compareOneWord(x, y) + 1); // CMP754_LT, _EQ or _GT
    }
    return comparePartialQuiet754(x, y);
}

PRIM_ALWAYS_INLINE Comparison754 comparePartialSignaling754WithWordPath(D128 x, D128 y) {
    if (d128_sameHighWordOneWord(x, y)) {
        return (Comparison754)(d128_compareSameHighWord(x, y) + 1); // CMP754_LT, _EQ or _GT
    }
    if (d128_bothOneWord(x, y)) {
        return (Comparison754)(d128_compareOneWord(x, y) + 1); // CMP754_LT, _EQ or _GT
    }
    return comparePartialSignaling754(x, y);
}

// IEEE 754 quiet compare. Returns a `CMP754_*` code; NaN operands yield
// `CMP754_UNORDERED`.
PRIM_ALWAYS_INLINE int d128_comparePartial(D128 x, D128 y) { return comparePartialQuiet754WithWordPath(x, y); }

// IEEE 754 signaling compare. As `d128_comparePartial`, but signals invalid on any
// NaN. Returns a `CMP754_*` code.
PRIM_ALWAYS_INLINE int d128_comparePartialSignaling(D128 x, D128 y) {
    return comparePartialSignaling754WithWordPath(x, y);
}

// Quiet Boolean predicates without a context.

PRIM_ALWAYS_INLINE bool d128_isEqual(D128 x, D128 y) {
    return comparePartialQuiet754WithWordPath(x, y) == CMP754_EQ;
}

PRIM_ALWAYS_INLINE bool d128_isNotEqual(D128 x, D128 y) {
    return comparePartialQuiet754WithWordPath(x, y) != CMP754_EQ;
}

PRIM_ALWAYS_INLINE bool d128_isLess(D128 x, D128 y) {
    return comparePartialQuiet754WithWordPath(x, y) == CMP754_LT;
}

PRIM_ALWAYS_INLINE bool d128_isLessEqual(D128 x, D128 y) {
    Comparison754 r = comparePartialQuiet754WithWordPath(x, y);
    return r == CMP754_LT || r == CMP754_EQ;
}

PRIM_ALWAYS_INLINE bool d128_isGreater(D128 x, D128 y) {
    return comparePartialQuiet754WithWordPath(x, y) == CMP754_GT;
}

PRIM_ALWAYS_INLINE bool d128_isGreaterEqual(D128 x, D128 y) {
    Comparison754 r = comparePartialQuiet754WithWordPath(x, y);
    return r == CMP754_GT || r == CMP754_EQ;
}

PRIM_ALWAYS_INLINE bool d128_isUnordered(D128 x, D128 y) {
    return comparePartialQuiet754WithWordPath(x, y) == CMP754_UNORDERED;
}

PRIM_ALWAYS_INLINE bool d128_isOrdered(D128 x, D128 y) {
    return comparePartialQuiet754WithWordPath(x, y) != CMP754_UNORDERED;
}

// `not(x > y)` -- true when `x <= y` or unordered. Distinct from
// `isLessEqual` because NaN cases differ: this returns true on
// unordered, the other false.
PRIM_ALWAYS_INLINE bool d128_isNotGreater(D128 x, D128 y) {
    return comparePartialQuiet754WithWordPath(x, y) != CMP754_GT;
}

// `not(x < y)` -- true when `x >= y` or unordered.
PRIM_ALWAYS_INLINE bool d128_isNotLess(D128 x, D128 y) {
    return comparePartialQuiet754WithWordPath(x, y) != CMP754_LT;
}

// True when `x > y` or unordered.
PRIM_ALWAYS_INLINE bool d128_isGreaterUnordered(D128 x, D128 y) {
    Comparison754 r = comparePartialQuiet754WithWordPath(x, y);
    return r == CMP754_GT || r == CMP754_UNORDERED;
}

// True when `x < y` or unordered.
PRIM_ALWAYS_INLINE bool d128_isLessUnordered(D128 x, D128 y) {
    Comparison754 r = comparePartialQuiet754WithWordPath(x, y);
    return r == CMP754_LT || r == CMP754_UNORDERED;
}

// Signaling Boolean predicates without a context.

PRIM_ALWAYS_INLINE bool d128_isEqualSignaling(D128 x, D128 y) {
    return comparePartialSignaling754WithWordPath(x, y) == CMP754_EQ;
}

PRIM_ALWAYS_INLINE bool d128_isNotEqualSignaling(D128 x, D128 y) {
    return comparePartialSignaling754WithWordPath(x, y) != CMP754_EQ;
}

PRIM_ALWAYS_INLINE bool d128_isLessSignaling(D128 x, D128 y) {
    return comparePartialSignaling754WithWordPath(x, y) == CMP754_LT;
}

PRIM_ALWAYS_INLINE bool d128_isLessEqualSignaling(D128 x, D128 y) {
    Comparison754 r = comparePartialSignaling754WithWordPath(x, y);
    return r == CMP754_LT || r == CMP754_EQ;
}

PRIM_ALWAYS_INLINE bool d128_isGreaterSignaling(D128 x, D128 y) {
    return comparePartialSignaling754WithWordPath(x, y) == CMP754_GT;
}

PRIM_ALWAYS_INLINE bool d128_isGreaterEqualSignaling(D128 x, D128 y) {
    Comparison754 r = comparePartialSignaling754WithWordPath(x, y);
    return r == CMP754_GT || r == CMP754_EQ;
}

PRIM_ALWAYS_INLINE bool d128_isUnorderedSignaling(D128 x, D128 y) {
    return comparePartialSignaling754WithWordPath(x, y) == CMP754_UNORDERED;
}

PRIM_ALWAYS_INLINE bool d128_isOrderedSignaling(D128 x, D128 y) {
    return comparePartialSignaling754WithWordPath(x, y) != CMP754_UNORDERED;
}

PRIM_ALWAYS_INLINE bool d128_isNotGreaterSignaling(D128 x, D128 y) {
    return comparePartialSignaling754WithWordPath(x, y) != CMP754_GT;
}

PRIM_ALWAYS_INLINE bool d128_isNotLessSignaling(D128 x, D128 y) {
    return comparePartialSignaling754WithWordPath(x, y) != CMP754_LT;
}

PRIM_ALWAYS_INLINE bool d128_isGreaterUnorderedSignaling(D128 x, D128 y) {
    Comparison754 r = comparePartialSignaling754WithWordPath(x, y);
    return r == CMP754_GT || r == CMP754_UNORDERED;
}

PRIM_ALWAYS_INLINE bool d128_isLessUnorderedSignaling(D128 x, D128 y) {
    Comparison754 r = comparePartialSignaling754WithWordPath(x, y);
    return r == CMP754_LT || r == CMP754_UNORDERED;
}

#endif

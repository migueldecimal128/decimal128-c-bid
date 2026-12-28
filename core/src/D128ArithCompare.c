// SPDX-License-Identifier: MIT
#include "D128ArithCompare.h"

#include <stddef.h> // NULL
#include <stdint.h>

#include "BExpMinMax.h"
#include "CalcBitLenDigitLen.h"
#include "MulPow10.h"
#include "U128Arith.h" // cmp_int_128x128, fromLoHi
#include "Verify.h"

// MARK: - Tri-state cores

static int compareBExpMagnitudeFnzFnz(int xQExp, int xBitLen, int xDigitLen,
                                      int yQExp, int yBitLen, int yDigitLen);
static int eExpFnz(int qExp, int digitLen);
static Comparison754 compareFinFin(D128 x, D128 y);
static Comparison754 compareNonFinite(D128 x, D128 y);

// The subtraction frame (csharp-bid-migration-workorder.md Section 3.4): the
// subtract gate, verbatim. The exponents are equal (sign-masked, so unlike signs
// stay in the gate), the coefficients sum below 2^112 (so both are canonical), and
// x is not a special or Case B (which covers y, as the exponents are equal and the
// term reads no sign). Inside it a zero test is a bare OR and the magnitudes compare
// as they are. -1 when the gate does not decide. Its population raises no flags,
// so the quiet, signaling and _ctx cores share it.
static inline int compareFastAligned(D128 x, D128 y) {
    int64_t xHi49 = d128_hi49(x), yHi49 = d128_hi49(y);
    int64_t xSae = d128_qExpAndSignBit(x), ySae = d128_qExpAndSignBit(y);
    if ((d128_saeExpOnly(xSae ^ ySae) | ushr_64_64(xHi49 + yHi49, 48) | d128_isSpecialTerm(xSae)) != 0) {
        return -1;
    }
    int64_t xLo = d128_coeffLo64(x), yLo = d128_coeffLo64(y);
    if (xSae != ySae) {
        // Signs differ at equal exponents: the sign decides unless both are zero.
        if ((xLo | xHi49 | yLo | yHi49) == 0) { return CMP754_EQ; }
        return (d128_signFlag(x)) ? CMP754_LT : CMP754_GT;
    }
    int cmpMag = cmp_int_128x128(xLo, xHi49, yLo, yHi49);
    return comparison754_fromSignum((d128_signFlag(x)) ? -cmpMag : cmpMag);
}

// The canonical specials, from the cores' entry gates: at least one operand is an
// infinity or a NaN. NaN operands are unordered.
static PRIM_NOINLINE Comparison754 compareSpecialsQuiet(D128 x, D128 y) {
    if (d128_isNaN(x) || d128_isNaN(y)) { return CMP754_UNORDERED; }
    return compareNonFinite(x, y);
}

static PRIM_NOINLINE Comparison754 compareSpecialsSignaling(D128 x, D128 y) {
    if (d128_isNaN(x) || d128_isNaN(y)) {
        signalInvalidCompare_quiet();
        return CMP754_UNORDERED;
    }
    return compareNonFinite(x, y);
}

static PRIM_NOINLINE Comparison754 compareSpecialsQuiet_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_isNaN(x) || d128_isNaN(y)) {
        if (d128_isSignaling(x) || d128_isSignaling(y)) {
            (void)ctxSignalInvalidOperation_ctxnull(ctx, INVALID_CAUSE_SNAN_OPERAND, D128_QNAN0);
        }
        return CMP754_UNORDERED;
    }
    return compareNonFinite(x, y);
}

static PRIM_NOINLINE Comparison754 compareSpecialsSignaling_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_isNaN(x) || d128_isNaN(y)) {
        InvalidCause cause = (d128_isSignaling(x) || d128_isSignaling(y))
                                 ? INVALID_CAUSE_SNAN_OPERAND
                                 : INVALID_CAUSE_NAN_OPERAND;
        (void)ctxSignalInvalidOperation_ctxnull(ctx, cause, D128_QNAN0);
        return CMP754_UNORDERED;
    }
    return compareNonFinite(x, y);
}

// x and y one-word (d128_bothOneWord): a zero or differing signs decide by the signs
// alone, x's signed sense (-1, 0 or 1) against y's; otherwise d128_compareOneWord.
// The early return is a branch, which costs nothing at the entries' call sites: it is
// out of line, past their inline same-high-word test.
static inline Comparison754 compareOneWordPair(D128 x, D128 y) {
    uint64_t xCoefficient = (uint64_t)d128_coeffLo64(x), yCoefficient = (uint64_t)d128_coeffLo64(y);
    int xNegative = (int)(((uint64_t)d128_rawHi64(x) >> D128_HI64_SIGN_SHIFT) & 1);
    int yNegative = (int)(((uint64_t)d128_rawHi64(y) >> D128_HI64_SIGN_SHIFT) & 1);
    if (xCoefficient == 0 || yCoefficient == 0 || xNegative != yNegative) {
        int xSense = (xCoefficient == 0) ? 0 : 1 - 2 * xNegative;
        int ySense = (yCoefficient == 0) ? 0 : 1 - 2 * yNegative;
        return comparison754_fromSignum((xSense > ySense) - (xSense < ySense));
    }
    return comparison754_fromSignum(d128_compareOneWord(x, y));
}

PRIM_NOINLINE Comparison754 comparePartialQuiet754(D128 x, D128 y) {
    // Tri-state cores. Quiet: signals only on sNaN; signaling: on any NaN. The non-ctx
    // forms discard flags; the _ctx forms accumulate invalidOperation.
    if (d128_bothOneWord(x, y)) { return compareOneWordPair(x, y); }
    int fast = compareFastAligned(x, y);
    if (fast >= 0) { return (Comparison754)fast; }
    D128_CANONICAL_ENTRY2(x, y, comparePartialQuiet754(x, y), return compareSpecialsQuiet(x, y));
    return compareFinFin(x, y);
}

PRIM_NOINLINE Comparison754 comparePartialSignaling754(D128 x, D128 y) {
    if (d128_bothOneWord(x, y)) { return compareOneWordPair(x, y); }
    int fast = compareFastAligned(x, y);
    if (fast >= 0) { return (Comparison754)fast; }
    D128_CANONICAL_ENTRY2(x, y, comparePartialSignaling754(x, y), return compareSpecialsSignaling(x, y));
    return compareFinFin(x, y);
}

// MARK: - Public Int boundary


int cmpMagFnzFnz(D128 x, D128 y) {
    verify("", d128_isFiniteNonzero(x) && d128_isFiniteNonzero(y));
    int qDelta = d128_qExp(x) - d128_qExp(y);
    if (qDelta >= 34) { return 1; }
    if (qDelta <= -34) { return -1; }
    U128 xCoeff = d128_u128(x);
    U128 yCoeff = d128_u128(y);
    int xBitLen = bitLen_int_128(xCoeff.dw0, xCoeff.dw1);
    int yBitLen = bitLen_int_128(yCoeff.dw0, yCoeff.dw1);
    int xDigitLen = digitLen_int_128_withBitLen(xCoeff.dw0, xCoeff.dw1, xBitLen);
    int yDigitLen = digitLen_int_128_withBitLen(yCoeff.dw0, yCoeff.dw1, yBitLen);
    int cmpBExp = compareBExpMagnitudeFnzFnz(d128_qExp(x), xBitLen, xDigitLen,
                                             d128_qExp(y), yBitLen, yDigitLen);
    if (cmpBExp != 0) {
        return cmpBExp;
    }
    U128 xAligned = xCoeff;
    U128 yAligned = yCoeff;
    // |qDelta| is bounded by digitLen_max (34 for decimal128) because sciExps
    // match, so qDelta = digitLen_y - digitLen_x. The binary-bracket pre-check
    // makes typical qDelta small but doesn't tighten this worst-case bound.
    if (qDelta > 0) {
        xAligned = mulPow10_128_128(xAligned.dw0, xAligned.dw1, qDelta);
    } else if (qDelta < 0) {
        yAligned = mulPow10_128_128(yAligned.dw0, yAligned.dw1, -qDelta);
    }
    return cmp_int_128x128(xAligned.dw0, xAligned.dw1, yAligned.dw0, yAligned.dw1);
}

static int compareBExpMagnitudeFnzFnz(int xQExp, int xBitLen, int xDigitLen,
                                      int yQExp, int yBitLen, int yDigitLen) {
    int xE = eExpFnz(xQExp, xDigitLen);
    int yE = eExpFnz(yQExp, yDigitLen);
    if (xE != yE) {
        return (int)(((int64_t)(xE - yE) >> 63) | 1); // -1 or 1
    }
    if (calcBExpMin(xBitLen, xQExp) > calcBExpMax(yBitLen, yQExp)) {
        return 1;
    }
    if (calcBExpMax(xBitLen, xQExp) < calcBExpMin(yBitLen, yQExp)) {
        return -1;
    }
    return 0;
}

static int eExpFnz(int qExp, int digitLen) {
    verify("", digitLen > 0);
    return qExp + digitLen - 1;
}
// MARK: - Quiet Boolean predicates (no ctx)

static Comparison754 compareFinFin(D128 x, D128 y) {
    verify("", d128_bothFinite(x, y));
    // Every caller has passed the D8 gate: both are canonical finite.
    if (d128_isZeroGivenFiniteCanonical(x)) {
        if (d128_isZeroGivenFiniteCanonical(y)) { return CMP754_EQ; }
        return (d128_signFlag(y)) ? CMP754_GT : CMP754_LT;
    }
    if (d128_isZeroGivenFiniteCanonical(y)) {
        return (d128_signFlag(x)) ? CMP754_LT : CMP754_GT;
    }
    bool xSignFlag = d128_signFlag(x);
    if (xSignFlag != d128_signFlag(y)) {
        return (xSignFlag) ? CMP754_LT : CMP754_GT;
    }
    int cmpMag = cmpMagFnzFnz(x, y);
    if (cmpMag == 0) { return CMP754_EQ; }
    int signed_ = (xSignFlag) ? -cmpMag : cmpMag;
    return comparison754_fromSignum(signed_);
}

static Comparison754 compareNonFinite(D128 x, D128 y) {
    verify("", !d128_isNaN(x) && !d128_isNaN(y));
    verify("", d128_isInfinite(x) || d128_isInfinite(y));
    if (d128_isInfinite(x) && d128_isInfinite(y)) {
        if (d128_signFlag(x) == d128_signFlag(y)) { return CMP754_EQ; }
        return (d128_signFlag(x)) ? CMP754_LT : CMP754_GT;
    }
    if (d128_isInfinite(x)) { return (d128_signFlag(x)) ? CMP754_LT : CMP754_GT; }
    return (d128_signFlag(y)) ? CMP754_GT : CMP754_LT;
}

Comparison754 comparePartialQuiet754_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_bothOneWord(x, y)) { return compareOneWordPair(x, y); }
    int fast = compareFastAligned(x, y);
    if (fast >= 0) { return (Comparison754)fast; }
    D128_CANONICAL_ENTRY2(x, y, comparePartialQuiet754_ctx(x, y, ctx), return compareSpecialsQuiet_ctx(x, y, ctx));
    return compareFinFin(x, y);
}

Comparison754 comparePartialSignaling754_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_bothOneWord(x, y)) { return compareOneWordPair(x, y); }
    int fast = compareFastAligned(x, y);
    if (fast >= 0) { return (Comparison754)fast; }
    D128_CANONICAL_ENTRY2(x, y, comparePartialSignaling754_ctx(x, y, ctx),
                          return compareSpecialsSignaling_ctx(x, y, ctx));
    return compareFinFin(x, y);
}

int d128_comparePartial_ctx(D128 x, D128 y, Context *ctx) { return comparePartialQuiet754_ctx(x, y, ctx); }

int d128_comparePartialSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx);
}

// MARK: - Quiet Boolean predicates (ctx)

bool d128_isEqual_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) == CMP754_EQ;
}
bool d128_isNotEqual_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) != CMP754_EQ;
}
bool d128_isLess_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) == CMP754_LT;
}
bool d128_isLessEqual_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialQuiet754_ctx(x, y, ctx);
    return r == CMP754_LT || r == CMP754_EQ;
}
bool d128_isGreater_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) == CMP754_GT;
}
bool d128_isGreaterEqual_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialQuiet754_ctx(x, y, ctx);
    return r == CMP754_GT || r == CMP754_EQ;
}
bool d128_isUnordered_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) == CMP754_UNORDERED;
}
bool d128_isOrdered_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) != CMP754_UNORDERED;
}
bool d128_isNotGreater_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) != CMP754_GT;
}
bool d128_isNotLess_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) != CMP754_LT;
}
bool d128_isGreaterUnordered_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialQuiet754_ctx(x, y, ctx);
    return r == CMP754_GT || r == CMP754_UNORDERED;
}
bool d128_isLessUnordered_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialQuiet754_ctx(x, y, ctx);
    return r == CMP754_LT || r == CMP754_UNORDERED;
}

// MARK: - Signaling Boolean predicates (ctx)

bool d128_isEqualSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) == CMP754_EQ;
}
bool d128_isNotEqualSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) != CMP754_EQ;
}
bool d128_isLessSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) == CMP754_LT;
}
bool d128_isLessEqualSignaling_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialSignaling754_ctx(x, y, ctx);
    return r == CMP754_LT || r == CMP754_EQ;
}
bool d128_isGreaterSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) == CMP754_GT;
}
bool d128_isGreaterEqualSignaling_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialSignaling754_ctx(x, y, ctx);
    return r == CMP754_GT || r == CMP754_EQ;
}
bool d128_isUnorderedSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) == CMP754_UNORDERED;
}
bool d128_isOrderedSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) != CMP754_UNORDERED;
}
bool d128_isNotGreaterSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) != CMP754_GT;
}
bool d128_isNotLessSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) != CMP754_LT;
}
bool d128_isGreaterUnorderedSignaling_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialSignaling754_ctx(x, y, ctx);
    return r == CMP754_GT || r == CMP754_UNORDERED;
}
bool d128_isLessUnorderedSignaling_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialSignaling754_ctx(x, y, ctx);
    return r == CMP754_LT || r == CMP754_UNORDERED;
}

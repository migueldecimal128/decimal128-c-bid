// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128MinMax.h"

#include "D128ArithCompare.h" // cmpMagFnzFnz
#include "D128TotalOrder.h"   // d128_cmpTotal
#include "Flags.h"
#include "Verify.h"

#define MM_MAX 1
#define MM_MAG 2
#define MM_NUM 4

#define MM_minOp 0
#define MM_maxOp (MM_MAX)
#define MM_minMagOp (MM_MAG)
#define MM_maxMagOp (MM_MAX | MM_MAG)
#define MM_minNumOp (MM_NUM)
#define MM_maxNumOp (MM_MAX | MM_NUM)
#define MM_minMagNumOp (MM_MAG | MM_NUM)
#define MM_maxMagNumOp (MM_MAX | MM_MAG | MM_NUM)

static D128 minMaxImpl(D128 x, D128 y, int op);
static D128 minMaxNonNaN(D128 x, D128 y, int op);
static D128 minMaxNaN(D128 x, D128 y, int op);
static D128 propagateNAN(D128 x, D128 y);
static int cmpNumericSigned(D128 x, D128 y);
static int cmpNumericMagnitude(D128 x, D128 y);

D128 d128_minimum(D128 x, D128 y) { return minMaxImpl(x, y, MM_minOp); }
D128 d128_maximum(D128 x, D128 y) { return minMaxImpl(x, y, MM_maxOp); }
D128 d128_minimumNumber(D128 x, D128 y) { return minMaxImpl(x, y, MM_minNumOp); }
D128 d128_maximumNumber(D128 x, D128 y) { return minMaxImpl(x, y, MM_maxNumOp); }
D128 d128_minimumMagnitude(D128 x, D128 y) { return minMaxImpl(x, y, MM_minMagOp); }
D128 d128_maximumMagnitude(D128 x, D128 y) { return minMaxImpl(x, y, MM_maxMagOp); }
D128 d128_minimumMagnitudeNumber(D128 x, D128 y) { return minMaxImpl(x, y, MM_minMagNumOp); }
D128 d128_maximumMagnitudeNumber(D128 x, D128 y) { return minMaxImpl(x, y, MM_maxMagNumOp); }

static D128 minMaxImpl(D128 x, D128 y, int op) {
    D128_CANONICAL_ENTRY2(x, y, minMaxImpl(x, y, op), D128_SPECIALS_IN_BODY);
    if (!d128_isNaN(x) && !d128_isNaN(y)) {
        return minMaxNonNaN(x, y, op);
    }
    return minMaxNaN(x, y, op);
}

static D128 minMaxNonNaN(D128 x, D128 y, int op) {
    int cmp;
    if ((op & MM_MAG) != 0) {
        cmp = cmpNumericMagnitude(x, y);
    } else {
        cmp = cmpNumericSigned(x, y);
    }
    if (cmp == 0) {
        cmp = d128_cmpTotal(x, y);
    }
    // cmp >= 0 means x >= y. For max pick x; for min pick y.
    bool pickX = (cmp >= 0) == ((op & MM_MAX) != 0);
    return (pickX) ? x : y;
}

static D128 minMaxNaN(D128 x, D128 y, int op) {
    verify("", d128_isNaN(x) || d128_isNaN(y));
    if ((op & MM_NUM) != 0) {
        // numeric: NaN treated as missing operand.
        if (!d128_isNaN(x)) {
            if (d128_isSignaling(y)) { signalInvalidCmp754_quiet(); }
            return x;
        }
        if (!d128_isNaN(y)) {
            if (d128_isSignaling(x)) { signalInvalidCmp754_quiet(); }
            return y;
        }
        // both NaN: fall through
    }
    return propagateNAN(x, y);
}

static D128 propagateNAN(D128 x, D128 y) {
    verify("", d128_isNaN(x) || d128_isNaN(y));
    if (d128_isSignaling(x)) { return d128_quieted(x); }
    if (d128_isSignaling(y)) { return d128_quieted(y); }
    if (d128_isNaN(x)) { return d128_quieted(x); }
    return d128_quieted(y);
}

// Signed numeric compare for min/max. Returns -1/0/1. Assumes no NaN.
// Treats +0 == -0. Cohort differences yield 0.
static int cmpNumericSigned(D128 x, D128 y) {
    verify("", !d128_isNaN(x) && !d128_isNaN(y));
    if (d128_bothFinite(x, y)) {
        if (d128_isZero(x) && d128_isZero(y)) { return 0; }
        if (d128_isZero(x)) { return (d128_signFlag(y)) ? 1 : -1; }
        if (d128_isZero(y)) { return (d128_signFlag(x)) ? -1 : 1; }
        bool xSignFlag = d128_signFlag(x);
        if (xSignFlag != d128_signFlag(y)) { return (xSignFlag) ? -1 : 1; }
        int cmpMag = cmpMagFnzFnz(x, y);
        return (xSignFlag) ? -cmpMag : cmpMag;
    }
    if (d128_isInfinite(x) && d128_isInfinite(y)) {
        if (d128_signFlag(x) == d128_signFlag(y)) { return 0; }
        return (d128_signFlag(x)) ? -1 : 1;
    }
    if (d128_isInfinite(x)) { return (d128_signFlag(x)) ? -1 : 1; }
    return (d128_signFlag(y)) ? 1 : -1;
}

// Unsigned magnitude compare for min/max. Returns -1/0/1. Assumes no NaN.
static int cmpNumericMagnitude(D128 x, D128 y) {
    verify("", !d128_isNaN(x) && !d128_isNaN(y));
    if (d128_isFiniteNonzero(x) && d128_isFiniteNonzero(y)) {
        return cmpMagFnzFnz(x, y);
    }
    int xInf = (d128_isInfinite(x)) ? 1 : 0;
    int yInf = (d128_isInfinite(y)) ? 1 : 0;
    int xZer = (d128_isZero(x)) ? 1 : 0;
    int yZer = (d128_isZero(y)) ? 1 : 0;
    return (xInf - yInf) | (yZer - xZer);
}

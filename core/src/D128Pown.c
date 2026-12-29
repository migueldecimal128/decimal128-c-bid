// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Pown.h"

#include <stddef.h> // NULL
#include <string.h> // memcpy, memset

#include "D128ArithDiv.h"    // d128_divide_rnd_ctxnull
#include "D128ArithMul.h"    // d128_square_rnd_ctxnull
#include "Finalize.h"        // finalize_128_ctxnull
#include "FinalizeTte.h"     // mul64, add64, bitLen_u64
#include "MultiPrecisionElementary.h"              // multiPrecisionPown128
#include "PrimitiveTables.h" // pow10_128_dw0/dw1, pow10_64
#include "U128Arith.h"       // fromLoHi_128_64x64
#include "Round05Up.h"
#include "DivPow10U64Reciprocal.h" // udiv128by64_pow10 (stripping trailing zeros)

// IEEE 754-2019 §9.2 pown(x, n) = x^n, Go's math/decimal Pown: the special
// cases and the exact powers decided from the coefficients, and the rest
// computed in multiple precision (MultiPrecisionElementary.c) and rounded once, so that the results
// are Go's bit for bit under ties to even. Go rounds only to nearest with ties
// to even; the other rounding directions round the same 37 digits and sticky
// bit, which serve any direction. The flags are decimal128-c's: zero to a
// negative power is a division by zero, and the rounding signals inexact,
// overflow and underflow.

// MARK: small n: the exact power, rounded once

// The exact path keeps c^|n| whole when it fits in this many bits (16 words).
#define EXACT_POWER_MAX_BITS 1024
#define EXACT_POWER_MAX_U64_COUNT (EXACT_POWER_MAX_BITS / 64)

// The digits the exact path hands to the rounding: the format's 34 and 3 more,
// as the multiple-precision path does, so a nonzero remainder below them only
// needs to be marked (RESIDUE_LT_HALF), never compared with a half.
#define EXACT_POWER_KEPT_DIGITS 37

static int trimmedU64Count(const uint64_t *words, int count) {
    while (count > 0 && words[count - 1] == 0) {
        count--;
    }
    return count;
}

static int u64StringBitLength(const uint64_t *words, int count) {
    return (count == 0) ? 0 : 64 * (count - 1) + bitLen_u64(words[count - 1]);
}

// multiplyU64Strings sets product (room for aCount + bCount words) to a * b and
// returns its word count without leading zero words.
static int multiplyU64Strings(uint64_t *product, const uint64_t *a, int aCount, const uint64_t *b,
                               int bCount) {
    memset(product, 0, (size_t)(aCount + bCount) * sizeof(uint64_t));
    for (int i = 0; i < aCount; i++) {
        uint64_t carry = 0;
        for (int j = 0; j < bCount; j++) {
            uint64_t low, carryLo, carrySum;
            uint64_t high = mul64(&low, a[i], b[j]);
            low = add64(&carryLo, low, product[i + j], 0);
            low = add64(&carrySum, low, carry, 0);
            product[i + j] = low;
            carry = high + carryLo + carrySum;
        }
        product[i + bCount] = carry;
    }
    return trimmedU64Count(product, aCount + bCount);
}

// multiplyU64StringBySmall multiplies words (count words, room for one more)
// by factor in place and returns the new count.
static int multiplyU64StringBySmall(uint64_t *words, int count, uint64_t factor) {
    uint64_t carry = 0;
    for (int i = 0; i < count; i++) {
        uint64_t low, carryLo;
        uint64_t high = mul64(&low, words[i], factor);
        words[i] = add64(&carryLo, low, carry, 0);
        carry = high + carryLo;
    }
    words[count] = carry;
    return trimmedU64Count(words, count + 1);
}

// powerOfTenU64String sets words (room for U64_STRING_MAX_COUNT) to 10^digits and
// returns its word count.
static int powerOfTenU64String(uint64_t *words, int digits) {
    words[0] = 1;
    int count = 1;
    for (; digits >= 19; digits -= 19) {
        count = multiplyU64StringBySmall(words, count, pow10_64(19));
    }
    if (digits > 0) {
        count = multiplyU64StringBySmall(words, count, pow10_64(digits));
    }
    return count;
}

// exactCoefficientPower sets power (room for 2 * EXACT_POWER_MAX_U64_COUNT words)
// to coefficient^count, by squaring and multiplying, and returns its word count.
// The caller has checked that the power fits in EXACT_POWER_MAX_BITS.
static int exactCoefficientPower(uint64_t *power, const uint64_t coefficient[2], int coefficientU64Count,
                                 uint64_t count) {
    uint64_t first[2 * EXACT_POWER_MAX_U64_COUNT], second[2 * EXACT_POWER_MAX_U64_COUNT];
    uint64_t *current = first, *next = second;
    memcpy(current, coefficient, (size_t)coefficientU64Count * sizeof(uint64_t));
    int currentU64Count = coefficientU64Count;
    for (int bit = bitLen_u64(count) - 2; bit >= 0; bit--) {
        currentU64Count = multiplyU64Strings(next, current, currentU64Count, current, currentU64Count);
        uint64_t *swap = current; current = next; next = swap;
        if (((count >> bit) & 1) != 0) {
            currentU64Count = multiplyU64Strings(next, current, currentU64Count, coefficient, coefficientU64Count);
            swap = current; current = next; next = swap;
        }
    }
    memcpy(power, current, (size_t)currentU64Count * sizeof(uint64_t));
    return currentU64Count;
}

// decimalDigitsAtMost returns a lower bound on the number of decimal digits of a
// positive integer of bitLength bits: the true count or one less.
static int decimalDigitsAtMost(int bitLength) { return (int)(((int64_t)(bitLength - 1) * 1233) >> 12) + 1; }

// pownByExactPower computes x^n, for a finite nonzero x and |n| >= 2, from the
// exact integer power of x's coefficient, rounded once: correctly rounded, so
// the result is the one Go gives. It returns false, and leaves the work to the
// multiple-precision path, when the power would not fit in EXACT_POWER_MAX_BITS
// or when the result is exact (whose exponent then follows the preferred one).
static bool pownByExactPower(D128 *result, D128 x, int n, Round rounding, Context *ctxnull) {
    U128 c128 = d128_u128(x);
    uint64_t coefficient[2] = {(uint64_t)c128.dw0, (uint64_t)c128.dw1};
    int exponent = d128_qExp(x);
    // Without trailing zeros, the power has none either, so a power longer than
    // the kept digits is never exact.
    for (;;) {
        uint64_t remainder, high, low;
        udiv128by64_pow10(&high, &low, &remainder, coefficient[1], coefficient[0], 1);
        if (remainder != 0) {
            break;
        }
        coefficient[0] = low;
        coefficient[1] = high;
        exponent++;
    }
    int coefficientU64Count = (coefficient[1] != 0) ? 2 : 1;
    uint64_t count = (n < 0) ? (uint64_t)(-(int64_t)n) : (uint64_t)n;
    int coefficientBits = u64StringBitLength(coefficient, coefficientU64Count);
    if ((uint64_t)coefficientBits * count > EXACT_POWER_MAX_BITS) {
        return false;
    }
    bool negative = d128_signFlag(x) && (n & 1) != 0;
    uint64_t power[2 * EXACT_POWER_MAX_U64_COUNT + 1];
    int powerU64Count = exactCoefficientPower(power, coefficient, coefficientU64Count, count);
    int powerBits = u64StringBitLength(power, powerU64Count);
    int64_t powerExponent = (int64_t)exponent * (int64_t)count;
    bool remainderNonzero = false;
    uint64_t kept[U64_STRING_MAX_COUNT];
    int64_t keptExponent;
    if (n > 0) {
        if (powerBits <= 126) {
            return false; // at most 38 digits: exact, or the multiple-precision path is as quick
        }
        // Drop all but the first 37 or 38 digits: power / 10^dropped.
        int dropped = decimalDigitsAtMost(powerBits) - EXACT_POWER_KEPT_DIGITS;
        uint64_t tenToDropped[U64_STRING_MAX_COUNT];
        int tenU64Count = powerOfTenU64String(tenToDropped, dropped);
        remainderNonzero = divideU64Strings(kept, power, powerU64Count, tenToDropped, tenU64Count);
        keptExponent = powerExponent + dropped;
    } else {
        // 1 / (power * 10^powerExponent) = (10^scale / power) * 10^(-scale - powerExponent),
        // with scale such that the quotient has 36 or 37 digits.
        int scale = decimalDigitsAtMost(powerBits) + EXACT_POWER_KEPT_DIGITS - 1;
        uint64_t tenToScale[U64_STRING_MAX_COUNT];
        int tenU64Count = powerOfTenU64String(tenToScale, scale);
        remainderNonzero = divideU64Strings(kept, tenToScale, tenU64Count, power, powerU64Count);
        keptExponent = -(int64_t)scale - powerExponent;
    }
    if (!remainderNonzero) {
        return false; // exact: the multiple-precision path gives the preferred exponent
    }
    // keptExponent is within a few million of zero: |exponent| <= 6177 + 33 and
    // count <= EXACT_POWER_MAX_BITS; finalize overflows or underflows it as needed.
    U128 keptCoefficient = fromLoHi_128_64x64((int64_t)kept[0], (int64_t)kept[1]);
    *result = finalize_128_ctxnull(negative, (int)keptExponent, keptCoefficient, RESIDUE_LT_HALF, rounding,
                                   ctxnull);
    return true;
}

// MARK: entries

D128 d128_pown_tte(D128 x, int n) { return d128_pown_rnd_ctxnull(x, n, ROUND_TIES_TO_EVEN, NULL); }

D128 d128_pown_rnd(D128 x, int n, Round rnd) { return d128_pown_rnd_ctxnull(x, n, rnd, NULL); }

D128 d128_pown_ctx(D128 x, int n, Context *ctx) { return d128_pown_rnd_ctxnull(x, n, ctx->round, ctx); }

D128 d128_pown_rnd_ctxnull(D128 x, int n, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_pown_rnd_ctxnull(x, n, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_pown_rnd_ctxnull(x, n, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isNaN(x)) {
        // pown(x, 0) is 1 unless x is a signaling NaN (IEEE 754-2019 §9.2).
        if (n == 0 && d128_isQuietNaN(x)) {
            return d128_fromInt64(1);
        }
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    if (d128_isFinite(x) && !d128_isZero(x)) {
        // One correctly rounded operation, whose preferred exponent is pown's
        // n * Q(x): the same result as the evaluation below, without it.
        switch (n) {
        case 1:
            return x;
        case 2:
            return d128_square_rnd_ctxnull(x, rounding, ctxnull);
        case -1:
            return d128_divide_rnd_ctxnull(d128_fromInt64(1), x, rounding, ctxnull);
        case 0:
            return d128_fromInt64(1);
        default: {
            D128 result;
            if (pownByExactPower(&result, x, n, rounding, ctxnull)) {
                return result;
            }
            break;
        }
        }
    }
    UnpackedDecimal dx = {UNPACKED_FINITE, d128_signFlag(x), {0, 0}, 0};
    if (d128_isInfinite(x)) {
        dx.kind = UNPACKED_INFINITY;
    } else {
        U128 c = d128_u128(x);
        dx.coefficient.lo = (uint64_t)c.dw0;
        dx.coefficient.hi = (uint64_t)c.dw1;
        dx.exponent = d128_qExp(x);
    }
    UnroundedResult r = multiPrecisionPown128(dx, n);
    if (r.value.kind == UNPACKED_INFINITY) {
        if (dx.kind == UNPACKED_FINITE) {
            return ctxSignalDivByZero_ctxnull(ctxnull, r.value.negative); // 0^(n<0)
        }
        return d128_infinity(r.value.negative); // inf^(n>0)
    }
    U128 c = fromLoHi_128_64x64((int64_t)r.value.coefficient.lo, (int64_t)r.value.coefficient.hi);
    // c has 37 digits when sticky is set, so the rounding drops at least three
    // and the fraction below c's last digit only breaks a tie among them.
    return finalize_128_ctxnull(r.value.negative, r.value.exponent, c, r.sticky ? RESIDUE_LT_HALF : RESIDUE_EXACT, rounding,
                                ctxnull);
}

// +/-1 carrying quantum exponent `qExp` (in [-33, 0]); coefficient is 10^(-qExp).
D128 d128_oneWithQExp(bool sign, int qExp) {
    int p = -qExp;
    U128 coeff = fromLoHi_128_64x64(pow10_128_dw0(p), pow10_128_dw1(p));
    return d128_fromSignQExpCoeff(sign, qExp, coeff);
}

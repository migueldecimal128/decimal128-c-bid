// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128RSqrt.h"

#include <stddef.h> // NULL

#include "CalcBitLenDigitLen.h"       // digitLen_u128
#include "D128StripTrailingZeros.h"   // d128_stripTrailingZeros
#include "Finalize.h"                 // finalize_256_ctxnull
#include "FixedPointExpLog.h"         // u128, mul_u64Array, sqr_u64Array, pow10_4, udiv128
#include "InvalidCause.h"
#include "MultiPrecisionElementary.h" // divideU64Strings
#include "Residue.h"
#include "U256Sqrt.h"                 // isqrtFloor
#include "Verify.h"
#include "Round05Up.h"

// rSqrt(x) = 1/sqrt(x), in whole numbers, as squareRoot is (U256Sqrt.c): for x = c * 10^q with
// q even (an odd q gives 10c and q - 1), 1/sqrt(x) = sqrt(10^m / c) * 10^-((m + q)/2) for an even m
// chosen so that R = floor(10^m / c) has 75 or 76 digits. Its floor square root s has 38 or 39
// digits, and the remainders of the division and of the root give where 1/sqrt(x) lies against s
// and s + 1/2 exactly: correctly rounded in every rounding direction, the exact results included.
// An exact result takes the preferred exponent -floor(Q(x)/2) (IEEE 754-2019 9.2.2), or as near
// to it as 34 digits allow. 1/sqrt(x) is between 10^-3073 and 10^3089, so it neither overflows
// nor underflows.

static D128 rSqrtFnz(D128 x, Round rounding, Context *ctxnull);

D128 d128_rSqrt_tte(D128 x) { return d128_rSqrt_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_rSqrt_rnd(D128 x, Round rnd) { return d128_rSqrt_rnd_ctxnull(x, rnd, NULL); }
D128 d128_rSqrt_ctx(D128 x, Context *ctx) { return d128_rSqrt_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_rSqrt_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_rSqrt_rnd_ctxnull(x, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_rSqrt_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isFinite(x)) {
        if (d128_isZero(x)) {
            // rSqrt(+-0) = +-inf, a pole: divideByZero (IEEE 754-2019 9.2.1).
            return ctxSignalDivByZero_ctxnull(ctxnull, d128_signFlag(x));
        }
        if (d128_signFlag(x)) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_SQUARE_ROOT_OF_NEG_FINITE_NON_ZERO,
                                                     D128_QNAN0);
        }
        return rSqrtFnz(x, rounding, ctxnull);
    }
    if (d128_isNaN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isInfinite(x));
    if (d128_signFlag(x)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_SQUARE_ROOT_OF_NEG_INFINITY, D128_QNAN0);
    }
    return d128_zero(false, 0); // rSqrt(+inf) = +0, no exception
}

// The number of words of w[0 ..< n] up to its top nonzero one, at least 1.
static int significantU64Indicator(const uint64_t *w, int n) {
    while ((n > 1) && (w[n - 1] == 0)) { n--; }
    return n;
}

// Whether w (n words) is a multiple of 10^k, k at most 19.
static bool isMultipleOfPow10(const uint64_t *w, int n, int k) {
    uint64_t rem = 0;
    for (int i = n - 1; i >= 0; i--) { (void)udiv128_pow10(&rem, rem, w[i], k); }
    return rem == 0;
}

static D128 rSqrtFnz(D128 x, Round rounding, Context *ctxnull) {
    U128 cx = d128_u128(x);
    int q = d128_qExp(x);
    uint64_t c[2] = {(uint64_t)cx.dw0, (uint64_t)cx.dw1};
    int qe = q;
    if ((q & 1) != 0) { // 10c * 10^(q - 1), below 10^35 < 2^117
        u128 ten = u128_add(u128_shl(pack_128_64x64(c[1], c[0]), 3), u128_shl(pack_128_64x64(c[1], c[0]), 1));
        c[0] = u128_lo(ten);
        c[1] = u128_hi(ten);
        qe = q - 1;
    }
    int d = digitLen_u128(c[0], c[1]);
    int m = 74 + d + ((74 + d) & 1); // even; 10^m / c is in (10^(m - d), 10^(m - d + 1)]
    // N = 10^m, m at most 110: below 2^366.
    uint64_t t1[4], t2[4], n[8];
    int m1 = (m > 77) ? 77 : m, m2 = m - m1;
    pow10_4(&t1[0], &t1[1], &t1[2], &t1[3], m1);
    pow10_4(&t2[0], &t2[1], &t2[2], &t2[3], m2);
    mul_u64Array(n, t1, 4, t2, 4);
    int nn = significantU64Indicator(n, 8), nc = significantU64Indicator(c, 2);
    // R = floor(N / c), below 10^76 < 2^253, and whether anything is left over.
    uint64_t quotient[U64_STRING_MAX_COUNT] = {0};
    bool fraction = divideU64Strings(quotient, n, nn, c, nc);
    uint64_t r[4] = {quotient[0], quotient[1], quotient[2], quotient[3]};
    U256 R = {.dw0 = (int64_t)r[0], .dw1 = (int64_t)r[1], .dw2 = (int64_t)r[2], .dw3 = (int64_t)r[3]};
    U256 sU = isqrtFloor(R); // s^2 <= R < (s + 1)^2
    uint64_t s[4] = {(uint64_t)sU.dw0, (uint64_t)sU.dw1, (uint64_t)sU.dw2, (uint64_t)sU.dw3};
    // rem = R - s^2, at most 2s
    uint64_t sq[8], rem[4], b = 0;
    sqr_u64Array(sq, s, 4);
    for (int i = 0; i < 4; i++) { b = subBorrow64(&rem[i], b, r[i], sq[i]); }
    // N / c - s^2 = rem + f, with f = (N mod c) / c in [0, 1). Against (s + 1/2)^2 - s^2 = s + 1/4:
    // rem < s is below a half, rem > s above; at rem = s it is f against 1/4.
    int cmp = 0;
    for (int i = 3; i >= 0 && cmp == 0; i--) { cmp = (rem[i] < s[i]) ? -1 : ((rem[i] > s[i]) ? 1 : 0); }
    bool remZero = (rem[0] | rem[1] | rem[2] | rem[3]) == 0;
    Residue residue;
    if (remZero && !fraction) {
        residue = RESIDUE_EXACT;
    } else if (cmp < 0) {
        residue = RESIDUE_LT_HALF;
    } else if (cmp > 0) {
        residue = RESIDUE_GT_HALF;
    } else {
        // N mod c = N - R c, below c < 2^117; 4 (N mod c) against c.
        uint64_t rc[6], left[2];
        mul_u64Array(rc, r, 4, c, 2);
        b = subBorrow64(&left[0], 0, n[0], rc[0]);
        b = subBorrow64(&left[1], b, n[1], rc[1]);
        u128 four = u128_shl(pack_128_64x64(left[1], left[0]), 2), cc = pack_128_64x64(c[1], c[0]);
        residue = u128_lt(four, cc) ? RESIDUE_LT_HALF : (u128_lt(cc, four) ? RESIDUE_GT_HALF : RESIDUE_HALF);
    }
    int resultQExp = -((qe + m) / 2); // qe and m even
    D128 result = finalize_256_ctxnull(false, resultQExp, sU, residue, rounding, ctxnull);
    if (residue == RESIDUE_EXACT) {
        // Exact if the digits the rounding dropped were zeros; then the preferred exponent
        // -floor(Q(x)/2), or as near as 34 digits allow.
        int sd = digitLen_u128(s[0], s[1]); // s <= 10^38 < 2^127
        if (sd > 34 && !isMultipleOfPow10(s, 2, sd - 34)) { return result; }
        int maxToStrip = -(q >> 1) - d128_qExp(result);
        if (maxToStrip > 0) { return d128_stripTrailingZeros(result, maxToStrip); }
    }
    return result;
}

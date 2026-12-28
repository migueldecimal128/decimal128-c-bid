// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Hypot.h"

#include <math.h>   // sqrt
#include <stddef.h> // NULL

#include "CalcBitLenDigitLen.h" // digitLen_u128
#include "Finalize.h"           // finalize_128_ctxnull
#include "FixedPointExpLog.h"   // u128, FixedThreeWords, fixed*, wordsMultiply, wordsSquare, wordsShiftRight
#include "Residue.h"
#include "Verify.h"
#include "Round05Up.h"

// hypot(x, y) = sqrt(x^2 + y^2), ported from decimal128-c-libbid 7180e91 (src/bid128_hypot.c,
// d128bid_hypot): both operands as whole numbers of a common power of ten, below 10^54, their
// squares summed exactly, and the whole-number square root of the sum with whether it is
// exact. That decides every result, rounded once: correctly rounded in every rounding
// direction. An exact result takes the preferred exponent min(Q(x), Q(y)) (IEEE 754-2019
// 9.2.2), or as near to it as 34 digits allow.

static D128 hypotSpecial(D128 x, D128 y, Context *ctxnull);
static void timesPow10(uint64_t r[4], u128 c, int k);
static D128 hypotFnzFnz(D128 x, D128 y, Round rounding, Context *ctxnull);

D128 d128_hypot_tte(D128 x, D128 y) { return d128_hypot_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_hypot_rnd(D128 x, D128 y, Round rnd) { return d128_hypot_rnd_ctxnull(x, y, rnd, NULL); }
D128 d128_hypot_ctx(D128 x, D128 y, Context *ctx) { return d128_hypot_rnd_ctxnull(x, y, ctx->round, ctx); }

D128 d128_hypot_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY2(x, y, d128_hypot_rnd_ctxnull(x, y, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_hypot_rnd_ctxnull(x, y, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isFiniteNonzero(x) && d128_isFiniteNonzero(y)) {
        return hypotFnzFnz(x, y, rounding, ctxnull);
    }
    return hypotSpecial(x, y, ctxnull);
}

// NaNs, infinities and zeros (IEEE 754-2019 9.2.1): hypot(+-inf, qNaN) and hypot(qNaN, +-inf)
// are +inf; a signaling NaN signals invalid; hypot(+-0, +-0) is +0. A zero gives the other
// operand's magnitude, exactly.
static D128 hypotSpecial(D128 x, D128 y, Context *ctxnull) {
    if (d128_isNaN(x) || d128_isNaN(y)) {
        if ((d128_isInfinite(x) && d128_isQuietNaN(y)) || (d128_isQuietNaN(x) && d128_isInfinite(y))) {
            return D128_POS_INFINITY;
        }
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    if (d128_isInfinite(x) || d128_isInfinite(y)) {
        return D128_POS_INFINITY;
    }
    // A zero: the other operand's magnitude, with the smaller of the two exponents, or as near
    // to it as 34 digits allow.
    int qx = d128_qExp(x), qy = d128_qExp(y), low = (qx < qy) ? qx : qy;
    if (d128_isZero(x) && d128_isZero(y)) {
        return d128_zero(false, low);
    }
    D128 other = d128_isZero(x) ? y : x;
    U128 c = d128_u128(other);
    int q = d128_qExp(other), pad = q - low, room = 34 - digitLen_u128((uint64_t)c.dw0, (uint64_t)c.dw1);
    pad = (pad > room) ? room : pad;
    u128 padded = wordsToUnsigned128((uint64_t)c.dw1, (uint64_t)c.dw0);
    if (pad > 0) {
        uint64_t t[4];
        timesPow10(t, padded, pad);
        padded = wordsToUnsigned128(t[1], t[0]);
    }
    return d128_fromSignQExpCoeff(false, q - pad, (U128){.dw0 = (int64_t)u128_lo(padded), .dw1 = (int64_t)u128_hi(padded)});
}

// r = c * 10^k, below 2^256.
static void timesPow10(uint64_t r[4], u128 c, int k) {
    uint64_t t[4], p[6], cw[2] = {u128_lo(c), u128_hi(c)};
    pow10_4(k, &t[0], &t[1], &t[2], &t[3]);
    wordsMultiply(p, t, 4, cw, 2);
    for (int i = 0; i < 4; i++) { r[i] = p[i]; }
}

// r = floor(sqrt(n)), of at most 188 bits, and whether it is exact.
static bool rootExact(uint64_t r[3], const uint64_t n[6]) {
    int top = 5;
    while (n[top] == 0) { top--; }
    int sh = (384 - 64 * top - bitLen_u64(n[top])) & ~1; // n 2^sh / 2^384 is in [1/4, 1)
    uint64_t m[6];
    for (int i = 5; i >= 0; i--) {
        int ws = sh >> 6, bs = sh & 63;
        uint64_t hi = (i >= ws) ? n[i - ws] : 0, lo = (i - 1 >= ws) ? n[i - ws - 1] : 0;
        m[i] = (bs == 0) ? hi : ((hi << bs) | (lo >> (64 - bs)));
    }
    FixedThreeWords a = fixedLoad(m + 3);
    // q = 1 / (2 sqrt a), in (1/2, 1]: from 50 bits by two Newton steps
    double d = 0.5 / sqrt((double)a.w[2] * 0x1p-64);
    FixedThreeWords q = {{0, 0, (d >= 0.99999999999999) ? ~UINT64_C(0) : (uint64_t)(d * 0x1p64)}};
    FixedThreeWords quarter = {{0, 0, UINT64_C(1) << 62}};
    uint64_t none;
    for (int i = 0; i < 2; i++) {
        FixedThreeWords u = fixedMultiply(fixedSquare(q), a); // near 1/4
        bool low = u.w[2] < quarter.w[2];
        FixedThreeWords t = low ? fixedSubtract(quarter, u) : fixedSubtract(u, quarter);
        t = fixedMultiply(t, q);
        t = fixedAdd(t, t, &none);
        q = low ? fixedAdd(q, t, &none) : fixedSubtract(q, t);
    }
    FixedThreeWords s = fixedMultiply(a, q); // sqrt(a) / 2, low by a few last bits
    wordsShiftRight(r, 3, s.w, 3, sh / 2 - 1);
    uint64_t p[6];
    for (;;) { // r is right, or off by one
        wordsSquare(p, r, 3);
        uint64_t b = 0, e[6], any = 0;
        for (int i = 0; i < 6; i++) {
            b = subBorrow64(b, n[i], p[i], &e[i]);
            any |= e[i];
        }
        if (b != 0) {
            b = subBorrow64(0, r[0], 1, &r[0]);
            b = subBorrow64(b, r[1], 0, &r[1]);
            r[2] -= b;
            continue;
        }
        if (any == 0) { return true; }
        uint64_t two[3] = {r[0] << 1, (r[1] << 1) | (r[0] >> 63), (r[2] << 1) | (r[1] >> 63)};
        if ((e[5] | e[4] | e[3]) == 0) {
            bool more = (e[2] != two[2]) ? (e[2] > two[2]) : ((e[1] != two[1]) ? (e[1] > two[1]) : (e[0] > two[0]));
            if (!more) { return false; }
        }
        b = addCarry64(0, r[0], 1, &r[0]);
        b = addCarry64(b, r[1], 0, &r[1]);
        r[2] += b;
    }
}

// z * 10^e, and residue for what follows it, rounded.
static D128 hypotResult(u128 z, int e, Residue residue, Round rounding, Context *ctxnull) {
    U128 coeff = {.dw0 = (int64_t)u128_lo(z), .dw1 = (int64_t)u128_hi(z)};
    return finalize_128_ctxnull(false, e, coeff, residue, rounding, ctxnull);
}

static D128 hypotFnzFnz(D128 x, D128 y, Round rounding, Context *ctxnull) {
    U128 cx = d128_u128(x), cy = d128_u128(y);
    u128 a = wordsToUnsigned128((uint64_t)cx.dw1, (uint64_t)cx.dw0), b = wordsToUnsigned128((uint64_t)cy.dw1, (uint64_t)cy.dw0);
    int qa = d128_qExp(x), qb = d128_qExp(y);
    // The power of ten just above each operand's first digit.
    int sa = qa + digitLen_u128((uint64_t)cx.dw0, (uint64_t)cx.dw1);
    int sb = qb + digitLen_u128((uint64_t)cy.dw0, (uint64_t)cy.dw1);
    if (sa < sb) {
        u128 t = a;
        a = b;
        b = t;
        int i = qa;
        qa = qb;
        qb = i;
        i = sa;
        sa = sb;
        sb = i;
    }
    if (sa - sb >= 20) { // a, and a relative 10^-38 at most
        int k = 34 - (sa - qa);
        uint64_t t[4];
        timesPow10(t, a, k);
        return hypotResult(wordsToUnsigned128(t[1], t[0]), qa - k, RESIDUE_LT_HALF, rounding, ctxnull);
    }
    // Both as whole numbers of 10^e, below 10^54, with at least 36 digits in the larger.
    int low = (qa < qb) ? qa : qb, e = low;
    if (sa - e < 36) { e = sa - 36; }
    uint64_t u[4], v[4], p[6], s[6], r[3], c = 0;
    timesPow10(u, a, qa - e);
    timesPow10(v, b, qb - e);
    wordsSquare(p, u, 3);
    wordsSquare(s, v, 3);
    for (int i = 0; i < 6; i++) { c = addCarry64(c, p[i], s[i], &s[i]); }
    bool exact = rootExact(r, s);
    int drop = sa - e - 36; // the root has sa - e or sa - e + 1 digits; keep 36 or 37
    if (exact && (drop == 0)) {
        // Back to the exponent 10^low, or as near as 34 digits allow
        u128 z = wordsToUnsigned128(r[1], r[0]);
        while (e < low) {
            uint64_t r10;
            u128 q10 = unsignedDividePow10(z, 1, &r10);
            if (r10 != 0) { break; }
            z = q10;
            e++;
        }
        return hypotResult(z, e, RESIDUE_EXACT, rounding, ctxnull);
    }
    uint64_t sticky = !exact;
    for (; drop > 0; drop -= 18) {
        int t = (drop < 18) ? drop : 18;
        uint64_t rem = 0;
        for (int i = 2; i >= 0; i--) { r[i] = udiv128_pow10(rem, r[i], t, &rem); }
        sticky |= rem;
        e += (drop < 18) ? drop : 18;
    }
    return hypotResult(wordsToUnsigned128(r[1], r[0]), e, sticky ? RESIDUE_LT_HALF : RESIDUE_EXACT, rounding, ctxnull);
}

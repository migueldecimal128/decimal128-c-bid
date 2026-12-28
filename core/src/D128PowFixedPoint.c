// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128PowFixedPoint.h"

#include <math.h> // ldexp, pow

#include "Finalize.h"           // finalize_128_ctxnull
#include "FixedPointExpLog.h"   // lnNear1, lnCore, addMultiple, expFixed, words_*
#include "Residue.h"

// Ported from decimal128-c-libbid 7180e91 (src/bid128_transcendental.c, d128bid_pow, from
// "|u| = |y ln x|" to expFixed). The callers there and here have already taken every
// special value, a negative x and an integer y.
bool d128_powFixedPoint(D128 x, D128 y, Round rounding, Context *ctxnull, D128 *out) {
    U128 cx = d128_u128(x), cy = d128_u128(y);
    u128 c = wordsToUnsigned128((uint64_t)cx.dw1, (uint64_t)cx.dw0), yc = wordsToUnsigned128((uint64_t)cy.dw1, (uint64_t)cy.dw0);
    int q = d128_qExp(x), yq = d128_qExp(y);
    bool yneg = d128_signFlag(y);

    // |u| = |y ln x|. ln x is from 10^-34 to 14300 in size.
    int ysci = yq + digitLen_u128(u128_lo(yc), u128_hi(yc)) - 1;
    uint64_t m[4] = {0};
    int shift = 192;
    bool lneg;
    u128 unit = ((q <= 0) && (q >= -34)) ? fixedTen(-q) : wordsToUnsigned128(0, 0);
    u128 d = u128_lt(unit, c) ? u128_sub(c, unit) : u128_sub(unit, c);
    if (u128_is0(d)) { return false; } // x = 1
    if (u128_lt(d, u128_shr(unit, 16))) {
        lneg = u128_lt(c, unit);
        shift = lnNear1(d, q, lneg, m);
    } else {
        int e = ((u128_hi(c) != 0) ? 64 + bitLen_u64(u128_hi(c)) : bitLen_u64(u128_lo(c))) - 1;
        u128 cf = (e == 0) ? wordsToUnsigned128(0, 0) : u128_shl(c, 128 - e);
        uint64_t v[3] = {0, u128_lo(cf), u128_hi(cf)};
        addMultiple(m, FIXED_LN10, 2, q);
        addMultiple(m, FIXED_LN2, 0, e);
        lnCore(v, m);
        lneg = (int64_t)m[3] < 0;
        if (lneg) { wordsNegate(m, 4); }
    }
    bool neg = lneg != yneg;
    double size = 0;
    if ((ysci > -50) && (ysci < 50)) {
        double l = ldexp((double)m[3] * 0x1p64 + (double)m[2], 128 - shift);
        size = l * doubleOfUnsigned128(yc) * pow(10, yq);
    } else if (ysci >= 50) {
        size = 1e9;
    }
    // Beyond the range, or so close to 1 that the result is 1 nudged: the caller's.
    if ((size > 14300) || (size < 1e-36)) { return false; }

    // u with 256 fraction bits. The error of ln x is below 2^-189, or 2^-172 of it as ln x is at
    // least 2^-17, and u is below 2^14, so e^u is off by less than 2^-45 of a unit in the last place.
    uint64_t p[7], w[11], o[5], ycw[2] = {u128_lo(yc), u128_hi(yc)};
    p[0] = 0; // 64 more fraction bits
    wordsMultiply(p + 1, m, 4, ycw, 2);
    shift += 64;
    if (yq >= 0) {
        uint64_t t[4];
        pow10_4(yq, &t[0], &t[1], &t[2], &t[3]);
        wordsMultiply(w, p, 7, t, 4);
    } else {
        int j = (15 - yq) >> 4;
        uint64_t tens = p10lo(16 * j + yq), s[7];
        wordsMultiply(w, p, 7, &tens, 1);
        // The lowest word is 0, and the highest too: m yc < 2^240 2^113, and 10^15 more fits.
        for (int i = 0; i < 7; i++) { s[i] = w[i + 1]; }
        shift -= 64;
        wordsMultiply(w, s, 7, FIXED_P10[j], 4);
        shift += FIXED_P10_SHIFT[j];
    }
    wordsShiftRight(o, 5, w, 11, shift - 256);

    u128 z;
    bool aboveHalf;
    int e10;
    if (!expFixed(o, neg, 0, false, 42, &z, &aboveHalf, &e10)) { return false; }
    // The fraction after z is neither 0 nor a half (expFixed), so the residue is one of the two.
    U128 coeff = {.dw0 = (int64_t)u128_lo(z), .dw1 = (int64_t)u128_hi(z)};
    *out = finalize_128_ctxnull(false, e10, coeff, aboveHalf ? RESIDUE_GT_HALF : RESIDUE_LT_HALF, rounding,
                                ctxnull);
    return true;
}

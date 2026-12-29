// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128LogBScaleB.h"

#include "CalcBitLenDigitLen.h" // digitLen_int_128
#include "DivPow10.h"           // div_128_pow10_checked_q128res
#include "Finalize.h"           // finalize_128_ctxnull
#include "MulPow10.h"           // mulPow10_128_128
#include <stddef.h> // NULL

#include "U128Arith.h" // isZero_bool_128, fromLoHi
#include "Round05Up.h"

static int imin(int a, int b) { return (a < b) ? a : b; }
static int imax(int a, int b) { return (a > b) ? a : b; }

D128 d128_logB_ctxnull(D128 x, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_logB_ctxnull(x, ctxnull), D128_SPECIALS_IN_BODY);
    if (d128_isZero(x)) {
        return ctxSignalDivByZero_ctxnull(ctxnull, true);
    }
    if (d128_isFiniteNonzero(x)) {
        return d128_fromInt64(d128_sciExp(x));
    }
    if (d128_isInfinite(x)) {
        return D128_POS_INFINITY;
    }
    return ctxNanOperand1_ctxnull(ctxnull, x);
}

D128 d128_scaleB_ctxnull(D128 x, int pow10Delta, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_scaleB_ctxnull(x, pow10Delta, ctxnull), D128_SPECIALS_IN_BODY);
    if (d128_isFinite(x)) {
        int pow10DeltaCapped = imax(imin(pow10Delta, 100000), -100000);
        int qNew = d128_qExp(x) + pow10DeltaCapped;
        Round rounding = (ctxnull != NULL) ? ctxnull->round : ROUND_TIES_TO_EVEN;
        if (rounding == ROUND_05_UP) {
            // Cold route: toward zero, then fix the last digit (Round05Up.h).
            Flags local = flags_make();
            Context tz = context_make(ROUND_TOWARD_ZERO, &local);
            D128 t = finalize_128_ctxnull(d128_signFlag(x), qNew, d128_u128(x), RESIDUE_EXACT,
                                          ROUND_TOWARD_ZERO, &tz);
            return round05Up_finish_ctxnull(t, &local, ctxnull);
        }
        return finalize_128_ctxnull(d128_signFlag(x), qNew, d128_u128(x), RESIDUE_EXACT, rounding,
                                ctxnull);
    }
    if (d128_isInfinite(x)) {
        return x;
    }
    return ctxNanOperand1_ctxnull(ctxnull, x);
}

bool d128_isSameQuantum(D128 x, D128 other) {
    D128_CANONICAL_ENTRY2(x, other, d128_isSameQuantum(x, other), D128_SPECIALS_IN_BODY);
    if (d128_isFinite(x)) {
        return d128_isFinite(other) && d128_qExp(x) == d128_qExp(other);
    }
    if (d128_isInfinite(x)) {
        return d128_isInfinite(other);
    }
    return d128_isNaN(other);
}

int64_t d128_quantumInt_ctxnull(D128 x, Context *ctxnull) {
    D128_CANONICAL_ENTRY1(x, d128_quantumInt_ctxnull(x, ctxnull), D128_SPECIALS_IN_BODY);
    if (d128_isFinite(x)) {
        return d128_qExp(x);
    }
    (void)ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_QUANTUM_OF_NON_FINITE, x);
    return INT64_MIN;
}

// Returns `x` rescaled to the quantum (encoded exponent) of `y`, per
// IEEE 754-2019 Section 5.3.2 `quantize`.
//
// The numerical value of `x` is rounded -- under `ctx`'s rounding -- to the
// exponent of `y`, keeping the sign of `x`. Moving to a *finer* quantum
// (`qExp(y) < qExp(x)`) appends zeros and is always exact; moving to
// a *coarser* quantum rounds and may signal `inexact`.
//
// | Inputs                          | Result                              |
// |---------------------------------|-------------------------------------|
// | both finite, fits in 34 digits  | value of `x` at `qExp(y)`           |
// | both finite, needs > 34 digits  | NaN, signals `invalidOperation`     |
// | both +/-inf                         | +/-inf with the sign of `x`             |
// | exactly one +/-inf                  | NaN, signals `invalidOperation`     |
// | any NaN                         | propagated NaN (sNaN => invalid)     |
//
// `quantize` never signals `overflow` or `underflow`: the target exponent
// comes from a valid operand, and the coefficient either shrinks (coarser)
// or is checked against precision up front (finer).
//
// This is the general body (rounding as a value, sink optional). The one-word
// entry `d128_quantize_rnd_ctxnull` and its `_tte` / `_rnd` / `_ctx` rungs are
// inline in D128LogBScaleB.h and come here for every other case -- the same
// factoring as the add and multiply entries. `quantize` is the sole rounding op
// with a `_rnd` form; the non-rounding neighbours (scaleB/logB/...) keep bare
// `_ctxnull`.
D128 d128_quantize_general_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY2(x, y, d128_quantize_general_rnd_ctxnull(x, y, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_quantize_general_rnd_ctxnull(x, y, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isNaN(x) || d128_isNaN(y)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    bool xInf = d128_isInfinite(x);
    bool yInf = d128_isInfinite(y);
    if (xInf || yInf) {
        if (xInf && yInf) {
            return d128_infinity(d128_signFlag(x));
        }
        return ctxSignalInvalidOperation_ctxnull(ctxnull,
                                             INVALID_CAUSE_QUANTIZE_EXACTLY_ONE_OPERAND_IS_INFINITE, D128_QNAN0);
    }

    // Both finite. Result takes x's sign and y's exponent.
    bool sign = d128_signFlag(x);
    int qTarget = d128_qExp(y);
    U128 coeff = d128_u128(x);

    if (isZero_bool_128(coeff.dw0, coeff.dw1)) {
        return d128_zero(sign, qTarget);
    }

    int delta = d128_qExp(x) - qTarget;
    if (delta == 0) {
        return x;
    }
    if (delta > 0) {
        // Finer quantum: append delta zeros (exact unless > 34 digits).
        if (digitLen_int_128(coeff.dw0, coeff.dw1) + delta > 34) {
            return ctxSignalInvalidOperation_ctxnull(
                ctxnull, INVALID_CAUSE_QUANTIZE_RESULT_WOULD_EXCEED_PRECISION, D128_QNAN0);
        }
        U128 scaled = mulPow10_128_128(coeff.dw0, coeff.dw1, delta);
        return finalize_128_ctxnull(sign, qTarget, scaled, RESIDUE_EXACT, rounding, ctxnull);
    }
    // Coarser quantum: drop -delta low digits, rounding via finalize.
    Quot128Residue qr = div_128_pow10_checked_q128res(coeff, -delta);
    U128 reduced = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
    return finalize_128_ctxnull(sign, qTarget, reduced, qr.residue, rounding, ctxnull);
}

// floor((2^128 - 1) / 10^k), 0 <= k <= 38, low word then high word.
static const uint64_t RECIP10_128[78] = {
    UINT64_C(0xffffffffffffffff), UINT64_C(0xffffffffffffffff), // k = 0
    UINT64_C(0x9999999999999999), UINT64_C(0x1999999999999999), // k = 1
    UINT64_C(0x28f5c28f5c28f5c2), UINT64_C(0x028f5c28f5c28f5c), // k = 2
    UINT64_C(0x9db22d0e56041893), UINT64_C(0x004189374bc6a7ef), // k = 3
    UINT64_C(0x295e9e1b089a0275), UINT64_C(0x00068db8bac710cb), // k = 4
    UINT64_C(0x84230fcf80dc3372), UINT64_C(0x0000a7c5ac471b47), // k = 5
    UINT64_C(0x8d36b4c7f3493858), UINT64_C(0x000010c6f7a0b5ed), // k = 6
    UINT64_C(0xf485787a6520ec08), UINT64_C(0x000001ad7f29abca), // k = 7
    UINT64_C(0x1873bf3f70834acd), UINT64_C(0x0000002af31dc461), // k = 8
    UINT64_C(0xb5a52cb98b405447), UINT64_C(0x000000044b82fa09), // k = 9
    UINT64_C(0x5ef6eadf5ab9a207), UINT64_C(0x000000006df37f67), // k = 10
    UINT64_C(0xbcb24aafef78f69a), UINT64_C(0x000000000afebff0), // k = 11
    UINT64_C(0x12dea11197f27f0f), UINT64_C(0x0000000001197998), // k = 12
    UINT64_C(0x68497681c2650cb4), UINT64_C(0x00000000001c25c2), // k = 13
    UINT64_C(0x70d42573603d4e12), UINT64_C(0x000000000002d093), // k = 14
    UINT64_C(0xbe7b9d58566c87ce), UINT64_C(0x000000000000480e), // k = 15
    UINT64_C(0xaca5f6226f0ada61), UINT64_C(0x0000000000000734), // k = 16
    UINT64_C(0x77aa3236a4b44909), UINT64_C(0x00000000000000b8), // k = 17
    UINT64_C(0x725dd1d243aba0e7), UINT64_C(0x0000000000000012), // k = 18
    UINT64_C(0xd83c94fb6d2ac34a), UINT64_C(0x0000000000000001), // k = 19
    UINT64_C(0x2f394219248446ba), UINT64_C(0x0000000000000000), // k = 20
    UINT64_C(0x04b8ed0283a6d3df), UINT64_C(0x0000000000000000), // k = 21
    UINT64_C(0x0078e480405d7b96), UINT64_C(0x0000000000000000), // k = 22
    UINT64_C(0x000c16d9a0095928), UINT64_C(0x0000000000000000), // k = 23
    UINT64_C(0x0001357c299a88ea), UINT64_C(0x0000000000000000), // k = 24
    UINT64_C(0x00001ef2d0f5da7d), UINT64_C(0x0000000000000000), // k = 25
    UINT64_C(0x00000318481895d9), UINT64_C(0x0000000000000000), // k = 26
    UINT64_C(0x0000004f3a68dbc8), UINT64_C(0x0000000000000000), // k = 27
    UINT64_C(0x00000007ec3daf94), UINT64_C(0x0000000000000000), // k = 28
    UINT64_C(0x00000000cad2f7f5), UINT64_C(0x0000000000000000), // k = 29
    UINT64_C(0x0000000014484bfe), UINT64_C(0x0000000000000000), // k = 30
    UINT64_C(0x0000000002073acc), UINT64_C(0x0000000000000000), // k = 31
    UINT64_C(0x000000000033ec47), UINT64_C(0x0000000000000000), // k = 32
    UINT64_C(0x000000000005313a), UINT64_C(0x0000000000000000), // k = 33
    UINT64_C(0x00000000000084ec), UINT64_C(0x0000000000000000), // k = 34
    UINT64_C(0x0000000000000d4a), UINT64_C(0x0000000000000000), // k = 35
    UINT64_C(0x0000000000000154), UINT64_C(0x0000000000000000), // k = 36
    UINT64_C(0x0000000000000022), UINT64_C(0x0000000000000000), // k = 37
    UINT64_C(0x0000000000000003), UINT64_C(0x0000000000000000), // k = 38
};

// q = floor(c / 10^k) and r = c mod 10^k, exactly, for a 128-bit c and
// 0 <= k <= 38. With m_k = floor((2^128 - 1) / 10^k) the estimate
// floor(c * m_k / 2^128) is q or q - 1, so one comparison of the candidate
// remainder with 10^k corrects it. For k >= 20, m_k fits one word and so does
// the quotient (below 2^128/10^20 < 2^62); for k <= 19, 10^k fits one word and
// so does the remainder.
static inline void divPow10Recip_128(uint64_t *q0, uint64_t *q1, uint64_t *r0,
                                     uint64_t *r1, uint64_t c0, uint64_t c1, int k) {
    uint64_t m0 = RECIP10_128[2 * k], m1 = RECIP10_128[2 * k + 1];
    uint64_t d0 = (uint64_t)pow10_128_dw0(k), d1 = (uint64_t)pow10_128_dw1(k);
    if (m1 == 0) {
        uint64_t h0 = (uint64_t)mul_128_64x64((int64_t)c0, (int64_t)m0).dw1;
        U128 p1 = mul_128_64x64((int64_t)c1, (int64_t)m0);
        uint64_t l1 = (uint64_t)p1.dw0 + h0;
        uint64_t q = (uint64_t)p1.dw1 + (l1 < h0);
        U128 pq = mul_128_64x64((int64_t)q, (int64_t)d0);
        uint64_t pl = (uint64_t)pq.dw0, ph = (uint64_t)pq.dw1 + q * d1;
        uint64_t rl = c0 - pl, rh = c1 - ph - (c0 < pl);
        if (rh > d1 || (rh == d1 && rl >= d0)) {
            q++;
            uint64_t b = rl < d0;
            rl -= d0;
            rh -= d1 + b;
        }
        *q0 = q; *q1 = 0; *r0 = rl; *r1 = rh;
        return;
    }
    U128 p00 = mul_128_64x64((int64_t)c0, (int64_t)m0);
    U128 p01 = mul_128_64x64((int64_t)c0, (int64_t)m1);
    U128 p10 = mul_128_64x64((int64_t)c1, (int64_t)m0);
    U128 p11 = mul_128_64x64((int64_t)c1, (int64_t)m1);
    // The middle column only for its carries, then the upper two.
    uint64_t t = (uint64_t)p00.dw1 + (uint64_t)p01.dw0;
    uint64_t k1 = t < (uint64_t)p00.dw1;
    uint64_t t2 = t + (uint64_t)p10.dw0;
    uint64_t k2 = t2 < t;
    uint64_t lo = (uint64_t)p11.dw0 + (uint64_t)p01.dw1;
    uint64_t hi = (uint64_t)p11.dw1 + (lo < (uint64_t)p01.dw1);
    uint64_t lo2 = lo + k1;
    hi += lo2 < lo;
    uint64_t lo3 = lo2 + (uint64_t)p10.dw1;
    hi += lo3 < lo2;
    uint64_t lo4 = lo3 + k2;
    hi += lo4 < lo3;
    U128 pq = mul_128_64x64((int64_t)lo4, (int64_t)d0);
    uint64_t pl = (uint64_t)pq.dw0, ph = (uint64_t)pq.dw1 + hi * d0;
    uint64_t rl = c0 - pl, rh = c1 - ph - (c0 < pl);
    if (rh != 0 || rl >= d0) {
        lo4++;
        hi += lo4 == 0;
        rl -= d0;
    }
    *q0 = lo4; *q1 = hi; *r0 = rl; *r1 = 0;
}

// quantize(x, y) for a finite x and a finite y whose exponent qTarget is d
// places above x's, 1 <= d <= 34, in any direction but Round05Up: the
// coefficient loses its d lowest digits, rounded in the direction, and the
// result takes y's exponent and x's sign. A one-word coefficient with d <= 19 is
// divided as the one-word entry divides it, every other by the exact 128-bit
// reciprocal division. The quotient is below 10^33, so the
// rounded coefficient is below 10^34, and qTarget is a valid operand's
// exponent, so nothing overflows or underflows: no digit count and no
// finalize. A zero x gives the zero of x's sign at qTarget, as the general
// body does. The remainder is exact, so half of 10^d (10^d is even) decides
// the nearest directions with one comparison.
static D128 quantizeCoarser_ctxnull(D128 x, int qTarget, int d, Round rounding, Context *ctxnull) {
    bool sign = d128_signFlag(x);
    uint64_t c0 = (uint64_t)d128_coeffLo64(x), c1 = (uint64_t)d128_hi49(x);
    uint64_t q0, q1, r0, r1, h0, h1;
    if (c1 == 0 && d <= 19) {
        // One word: the one-word entry's reciprocal multiply.
        uint64_t p = (uint64_t)pow10_128_dw0(d);
        q0 = (uint64_t)mul_128_64x64((int64_t)(c0 >> d), (int64_t)recip5_64_m(d)).dw1 >> recip5_64_s(d);
        q1 = 0;
        r0 = c0 - q0 * p; r1 = 0;
        h0 = p >> 1; h1 = 0;
    } else {
        divPow10Recip_128(&q0, &q1, &r0, &r1, c0, c1, d);
        uint64_t p0 = (uint64_t)pow10_128_dw0(d), p1 = (uint64_t)pow10_128_dw1(d);
        h0 = p0 >> 1 | p1 << 63;
        h1 = p1 >> 1;
    }
    bool nonzero = (r0 | r1) != 0;
    bool above = r1 > h1 || (r1 == h1 && r0 > h0);
    bool half = r1 == h1 && r0 == h0;
    bool up;
    switch (rounding) {
    case ROUND_TIES_TO_EVEN:    up = above || (half && (q0 & 1)); break;
    case ROUND_TIES_TO_AWAY:    up = above || half; break;
    case ROUND_TOWARD_ZERO:     up = false; break;
    case ROUND_TOWARD_POSITIVE: up = nonzero && !sign; break;
    case ROUND_TOWARD_NEGATIVE: up = nonzero && sign; break;
    default:                    up = nonzero; break; // ROUND_AWAY_FROM_ZERO
    }
    q0 += up;
    q1 += q0 < (uint64_t)up;
    if (nonzero && ctxnull != NULL) {
        flags_set(ctxnull->flags, EXC754_INEXACT);
    }
    return d128_fromSignQExpCoeff(sign, qTarget, fromLoHi_128_64x64((int64_t)q0, (int64_t)q1));
}

D128 d128_quantize_slow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    D128_CANONICAL_ENTRY2(x, y, d128_quantize_slow_rnd_ctxnull(x, y, rounding, ctxnull), D128_SPECIALS_IN_BODY);
    if (rounding != ROUND_05_UP && d128_isFinite(x) && d128_isFinite(y)) {
        int qTarget = d128_qExp(y);
        int d = qTarget - d128_qExp(x);
        if ((unsigned)(d - 1) < 34) {
            return quantizeCoarser_ctxnull(x, qTarget, d, rounding, ctxnull);
        }
    }
    return d128_quantize_general_rnd_ctxnull(x, y, rounding, ctxnull);
}

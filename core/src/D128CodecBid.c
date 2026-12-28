// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128CodecBid.h"

// decimal64 canonical maxima, each fitting one 64-bit word.
static const int64_t COEFF64_MAX = INT64_C(9999999999999999);  // 10^16 - 1
static const int64_t PAYLOAD64_MAX = INT64_C(999999999999999); // 10^15 - 1

// MARK: - Encode and decode

// The identity: the in-memory D128 is BID128, so its words are the interchange
// encoding. A non-canonical pattern carried through the Section 5.5.1 copy
// operations goes out unchanged.
U128 bid128Encode(D128 d) {
    return fromLoHi_128_64x64(d128_rawLo64(d), d128_rawHi64(d));
}

// The identity: the BID128 words as they are, a non-canonical pattern included
// (the operations read it as IEEE 754-2019 Section 3.5.2 says).
D128 bid128Decode(int64_t bidHi, int64_t bidLo) {
    return d128_make(bidLo, bidHi);
}

// MARK: - D128 convenience surface

D128 d128_from_bid128(U128 bid) {
    // Identity ingress: the words as they are; the operations classify them.
    return d128_make(bid.dw0, bid.dw1);
}

U128 d128_to_bid128(D128 x) {
    return bid128Encode(x);
}

// MARK: - Decimal64 (BID) decode

// Decodes a `D128` from a 64-bit BID-encoded decimal64 value (IEEE 754-2019
// Section 3.5.2). Every decimal64 value is a strict subset of decimal128, so this decode
// is exact and lossless -- there is no rounding, no context, and no signaling. The
// coefficient (<= 16 digits, < 2^54) and NaN payload (<= 15 digits) each fit in a
// single 64-bit word, so unlike `bid128Decode` this is entirely single-word.
//
// Non-canonical finite coefficients (those exceeding 10^16 - 1) are treated as
// zero per the IEEE specification. Non-canonical NaN payloads (>= 10^15) are
// canonicalized to zero.
D128 bid64Decode(int64_t bid64) {
    // IEEE 754-2019 Table 3.6 Decimal64 interchange-format parameters.
    const int bias = 398;
    const int w5 = 13;  // combination field width
    const int t = 50;   // trailing significand width

    bool sign = ushr_64_64(bid64, 63) != 0;
    int combination = (int)(ushr_64_64(bid64, t) & 0x1FFF);
    int64_t coeffT = bid64 & ((INT64_C(1) << t) - 1); // lower 50 bits of T

    int top2 = combination >> (w5 - 2);
    int top4 = combination >> (w5 - 4);
    int top5 = combination >> (w5 - 5);

    int64_t coeffPrefix;
    int qExp;

    if (top2 != 0x3) {
        // Case A: biased exponent in top 10 bits of G, coefficient prefix in
        // the low 3 bits of G.
        int biasedExponentE = combination >> 3;
        qExp = biasedExponentE - bias;
        coeffPrefix = (int64_t)(combination & 0x07);
    } else if (top4 != 0xF) {
        // Case B: biased exponent in middle 10 bits of G, coefficient prefix
        // = 8 + low bit of G (IEEE 754-2019 Section 3.5.2 c) 2) ii)).
        int biasedExponentE = (combination >> 1) & ((1 << 10) - 1);
        qExp = biasedExponentE - bias;
        coeffPrefix = 8 + (int64_t)(combination & 1);
    } else if (top5 == 0x1E) {
        return d128_infinity(sign); // Infinity: lower bits ignored.
    } else {
        verify("", top5 == 0x1F);
        // NaN: T is the 50-bit payload; payloads exceeding 10^15 - 1 are
        // canonicalized to zero.
        bool isSignaling = ((combination >> (w5 - 6)) & 1) != 0;
        int64_t payloadCanon;
        if (ucmp_int_64x64(coeffT, PAYLOAD64_MAX) > 0) {
            payloadCanon = 0;
        } else {
            payloadCanon = coeffT;
        }
        return d128_nan_64x64(sign, isSignaling, payloadCanon, 0);
    }

    // Finite: coefficient = prefix (bits 53..50) | T; fits one word, upper word 0.
    int64_t coeff = (int64_t)((uint64_t)coeffPrefix << t) | coeffT;

    // Non-canonical finite coefficient (> 10^16 - 1) is treated as zero.
    if (coeff == 0 || ucmp_int_64x64(coeff, COEFF64_MAX) > 0) {
        return d128_zero(sign, qExp);
    }
    return decimalFNZ_64x64(sign, qExp, coeff, 0);
}

// Decode a `D128` from a 64-bit BID-encoded decimal64 value, its bit pattern
// taken as one 64-bit word, mirroring the seam of `d128_from_bid128`.
D128 d128_from_bid64(int64_t bid64) {
    return bid64Decode(bid64);
}

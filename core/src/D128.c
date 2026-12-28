// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128.h"

// Non-finite combination-field prefixes: G0..G4 = 11110 (infinity), 11111 (NaN).
static const int64_t D128_INF_HI64 = INT64_C(0x1E) << 58;
static const int64_t D128_NAN_HI64 = INT64_C(0x1F) << 58;
// The NaN payload's part of the high word: T's top 46 bits.
static const int64_t D128_PAYLOAD_HI_MASK = (INT64_C(1) << 46) - 1;

// MARK: - Scientific exponent

int d128_sciExp(D128 x) {
    int digitLen = d128_digitLen(x);
    return (int)d128_qExp(x) + digitLen + (int)((-(int64_t)digitLen) >> 63);
}

// MARK: - Range predicates

bool d128_isSubnormal(D128 x) {
    return d128_isFiniteNonzero(x) && d128_sciExp(x) < -6143;
}

bool d128_isNormal(D128 x) {
    return d128_isFiniteNonzero(x) && d128_sciExp(x) >= -6143;
}

int d128_ieeeClass(D128 x) {
    if (d128_isSignaling(x)) { return CLASS_SIGNALING_NAN; }
    if (d128_isQuietNaN(x)) { return CLASS_QUIET_NAN; }
    if (d128_isInfinite(x)) {
        return (d128_isSignMinus(x)) ? CLASS_NEGATIVE_INFINITY : CLASS_POSITIVE_INFINITY;
    }
    if (d128_isZero(x)) {
        return (d128_isSignMinus(x)) ? CLASS_NEGATIVE_ZERO : CLASS_POSITIVE_ZERO;
    }
    if (d128_isSubnormal(x)) {
        return (d128_isSignMinus(x)) ? CLASS_NEGATIVE_SUBNORMAL : CLASS_POSITIVE_SUBNORMAL;
    }
    return (d128_isSignMinus(x)) ? CLASS_NEGATIVE_NORMAL : CLASS_POSITIVE_NORMAL;
}

// MARK: - Non-finite factories

D128 d128_infinity(bool sign) {
    int64_t signBit = (int64_t)((uint64_t)((sign) ? 1 : 0) << 63);
    return d128_make(0, D128_INF_HI64 | signBit);
}

D128 d128_nan_64x64(bool sign, bool signaling, int64_t payloadDw0, int64_t payloadDw1) {
    int64_t payload110Lo;
    int64_t payload110Hi;
    if (cmp_int_128x128_pow10(payloadDw0, payloadDw1, 33) >= 0) {
        payload110Lo = 0;
        payload110Hi = 0;
    } else {
        payload110Lo = payloadDw0;
        payload110Hi = payloadDw1;
    }
    // The payload sits in T: a canonical payload is below 10^33 < 2^110, so its
    // high part fits T's 46 bits below the combination field.
    verify("", ushr_64_64(payload110Hi, 46) == 0);
    int64_t signBit = (int64_t)((uint64_t)((sign) ? 1 : 0) << 63);
    int64_t snanBit = (int64_t)((signaling) ? 1 : 0) << 57; // G5
    return d128_make(payload110Lo, D128_NAN_HI64 | snanBit | signBit | payload110Hi);
}

U128 d128_nanPayload(D128 x) {
    if (!d128_isNaN(x)) {
        U128 z = {.dw0 = 0, .dw1 = 0};
        return z;
    }
    return fromLoHi_128_64x64(x.bidLo64, x.bidHi64 & D128_PAYLOAD_HI_MASK);
}

// MARK: - Canonical encodings

bool d128_isCanonicalNonFinite(D128 x) {
    if (d128_isSpecialTerm(d128_qExpAndSignBit(x)) == 0) {
        return isLt_pow10_34_bool_128(x.bidLo64, d128_hi49(x)); // Case A
    }
    if (d128_isFinite(x)) {
        return false; // Case B
    }
    if (d128_isInfinite(x)) {
        return ((x.bidHi64 & ((INT64_C(1) << 58) - 1)) | x.bidLo64) == 0;
    }
    return (x.bidHi64 & (((INT64_C(1) << 57) - 1) ^ D128_PAYLOAD_HI_MASK)) == 0
        && cmp_int_128x128_pow10(x.bidLo64, x.bidHi64 & D128_PAYLOAD_HI_MASK, 33) < 0;
}

D128 d128_canonicalized(D128 x) {
    if (d128_isCanonical(x)) {
        return x;
    }
    if (d128_isFinite(x)) {
        return d128_zero(d128_signFlag(x), d128_qExpFinite(x));
    }
    if (d128_isInfinite(x)) {
        return d128_infinity(d128_signFlag(x));
    }
    return d128_nan_64x64(d128_signFlag(x), d128_isSignaling(x), x.bidLo64, x.bidHi64 & D128_PAYLOAD_HI_MASK);
}

// Canonical non-finite constants (machine-checked against the factories above
// in test_d128).
const D128 D128_QNAN0 = {.bidLo64 = 0, .bidHi64 = INT64_C(0x7C00000000000000)};
const D128 D128_SNAN0 = {.bidLo64 = 0, .bidHi64 = INT64_C(0x7E00000000000000)};
const D128 D128_POS_INFINITY = {.bidLo64 = 0, .bidHi64 = INT64_C(0x7800000000000000)};
const D128 D128_NEG_INFINITY = {.bidLo64 = 0, .bidHi64 = (int64_t)UINT64_C(0xF800000000000000)};

// MARK: - Finite factories

static int64_t imin(int64_t a, int64_t b) { return (a < b) ? a : b; }
static int64_t imax(int64_t a, int64_t b) { return (a > b) ? a : b; }

D128 d128_zero(bool sign, int32_t qExp) {
    int32_t qClamped = (int32_t)imin(imax(qExp, -6176), 6111);
    U128 zero = {.dw0 = 0, .dw1 = 0};
    return d128_fromSignQExpCoeff(sign, qClamped, zero);
}

D128 decimalFNZ_128(bool sign, int32_t qExp, U128 coeff) {
    verify("", qExp >= -6176 && qExp <= 6111);
    verify("", coeff.dw0 != 0 || coeff.dw1 != 0);
    return d128_fromSignQExpCoeff(sign, qExp, coeff);
}

// Limb-native FNZ: pack the D128 straight from the coefficient dwords, without
// building a U128.
D128 decimalFNZ_64x64(bool sign, int32_t qExp, int64_t dw0, int64_t dw1) {
    verify("", qExp >= -6176 && qExp <= 6111);
    verify("", dw0 != 0 || dw1 != 0);
    verify("", isLt_pow10_34_bool_128(dw0, dw1));
    D128 d;
    d.bidLo64 = dw0;
    d.bidHi64 = (int64_t)(((uint64_t)((sign) ? 1 : 0) << D128_HI64_SIGN_SHIFT)
                          | ((uint64_t)(qExp + D128_QEXP_BIAS) << D128_HI64_QEXP_SHIFT)) | dw1;
    return d;
}

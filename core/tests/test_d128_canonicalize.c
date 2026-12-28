// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// d128_canonicalized and d128_qExpFinite, the IEEE 754-2019 Section 3.5.2 reading of
// raw BID128 patterns (csharp-bid's CanonicalizeTests). The identity on canonical
// encodings; an oversized coefficient (Case A at or above 10^34, every Case B
// pattern) reads as a zero at the encoding's quantum; an infinity drops its trailing
// bits; a NaN keeps its sign, signaling bit and a payload below 10^33 (else 0) and
// drops junk combination bits. Patterns are built from the interchange layout so
// each non-canonical class is hit explicitly.

#include "core_test.h"
#include "D128CodecBid.h"
#include "D128NonComputational.h"

// Case A high word: sign | biased E | the coefficient's high 49 bits.
static int64_t caseAHi(int sign, int biasedE, int64_t coeffHi49) {
    return (int64_t)(((uint64_t)sign << 63) | ((uint64_t)biasedE << 49) | (uint64_t)coeffHi49);
}

// Case B high word: sign | the 11 prefix | biased E two bits lower | high T bits.
static int64_t caseBHi(int sign, int biasedE, int64_t tHi47) {
    return (int64_t)(((uint64_t)sign << 63) | (UINT64_C(3) << 61) | ((uint64_t)biasedE << 47) | (uint64_t)tHi47);
}

#define BITS(expected, actual, what)                                                                          \
    do {                                                                                                     \
        D128 e_ = (expected), a_ = (actual);                                                                 \
        CHECK(d128_bitwiseEQ(e_, a_), "%s: expected %016llx:%016llx got %016llx:%016llx", (what),            \
              (unsigned long long)d128_rawHi64(e_), (unsigned long long)d128_rawLo64(e_),                    \
              (unsigned long long)d128_rawHi64(a_), (unsigned long long)d128_rawLo64(a_));                    \
    } while (0)

static void test_identityOnCanonical(void) {
    static const char *const CANONICAL[] = {
        "0", "-0", "0E-6176", "0E+6111", "1", "-1.5", "9999999999999999999999999999999999E+6111", "1E-6176",
        "Infinity", "-Infinity", "NaN",
    };
    for (size_t i = 0; i < sizeof CANONICAL / sizeof CANONICAL[0]; i++) {
        D128 v = dec(CANONICAL[i]);
        CHECK(d128_isCanonical(v), "%s: isCanonical", CANONICAL[i]);
        BITS(v, d128_canonicalized(v), CANONICAL[i]);
    }
    // A signaling NaN with a payload is canonical, and passes through bit-identical.
    D128 snan = d128_nan_64x64(true, true, 123, 0);
    BITS(snan, d128_canonicalized(snan), "-sNaN123");
}

static void test_caseAOversizedIsZeroAtQuantum(void) {
    const int64_t tenPow34Hi = INT64_C(0x0001ED09BEAD87C0);
    const int64_t tenPow34Lo = INT64_C(0x378D8E6400000000);
    D128 max = dec("9999999999999999999999999999999999"); // 10^34 - 1 at qExp 0
    CHECK(d128_hi49(max) == tenPow34Hi, "10^34 - 1: high 49 bits");
    CHECK(d128_coeffLo64(max) == tenPow34Lo - 1, "10^34 - 1: low word");

    static const int exponents[] = {0, 6176, 12287};
    for (size_t e = 0; e < sizeof exponents / sizeof exponents[0]; e++) {
        int biasedE = exponents[e];
        for (int sign = 0; sign <= 1; sign++) {
            // A coefficient of exactly 10^34: the smallest oversized Case A.
            D128 nc = d128_make(tenPow34Lo, caseAHi(sign, biasedE, tenPow34Hi));
            CHECK(!d128_isCanonical(nc), "Case A 10^34 E %d: isCanonical", biasedE);
            CHECK(!d128_isFiniteCanonical(nc), "Case A 10^34 E %d: isFiniteCanonical", biasedE);
            CHECK(d128_isZero(nc), "Case A 10^34 E %d: isZero", biasedE);
            CHECK(d128_qExpFinite(nc) == biasedE - 6176, "Case A 10^34 E %d: qExpFinite", biasedE);
            BITS(d128_zero(sign != 0, biasedE - 6176), d128_canonicalized(nc), "Case A 10^34");

            // A coefficient of all ones (2^113 - 1): the largest Case A pattern.
            D128 nc2 = d128_make(-1, caseAHi(sign, biasedE, D128_HI64_COEFF_MASK));
            BITS(d128_zero(sign != 0, biasedE - 6176), d128_canonicalized(nc2), "Case A 2^113 - 1");
        }
    }
}

static void test_caseBIsZeroAtQuantum(void) {
    static const int exponents[] = {0, 1, 6176, 12287};
    for (size_t e = 0; e < sizeof exponents / sizeof exponents[0]; e++) {
        int biasedE = exponents[e];
        for (int sign = 0; sign <= 1; sign++) {
            // Junk T bits, high and low, to show they are ignored.
            D128 nc = d128_make((int64_t)UINT64_C(0xDEADBEEFDEADBEEF), caseBHi(sign, biasedE, INT64_C(0x3FFFFFFFFFFF)));
            CHECK(!d128_isCanonical(nc), "Case B E %d: isCanonical", biasedE);
            CHECK(d128_isFinite(nc), "Case B E %d: isFinite", biasedE);
            CHECK(d128_isZero(nc), "Case B E %d: isZero", biasedE);
            CHECK(d128_qExpFinite(nc) == biasedE - 6176, "Case B E %d: qExpFinite", biasedE);
            BITS(d128_zero(sign != 0, biasedE - 6176), d128_canonicalized(nc), "Case B junk T");

            // Case B with T = 0 (coefficient 2^113 by its 100 prefix: still oversized).
            D128 nc2 = d128_make(0, caseBHi(sign, biasedE, 0));
            BITS(d128_zero(sign != 0, biasedE - 6176), d128_canonicalized(nc2), "Case B zero T");
        }
    }
}

static void test_infinityWithJunkIsCanonicalInfinity(void) {
    for (int sign = 0; sign <= 1; sign++) {
        int64_t infPrefix = (int64_t)(((uint64_t)sign << 63) | (UINT64_C(0x1E) << 58));
        D128 junkT = d128_make(-1, infPrefix | ((INT64_C(1) << 46) - 1)); // junk T
        D128 junkG = d128_make(0, infPrefix | (INT64_C(0x7FF) << 46));    // junk G5..G16
        CHECK(d128_isInfinite(junkT) && d128_isInfinite(junkG), "infinity with junk: isInfinite");
        CHECK(!d128_isCanonical(junkT) && !d128_isCanonical(junkG), "infinity with junk: isCanonical");
        BITS(d128_infinity(sign != 0), d128_canonicalized(junkT), "infinity, junk T");
        BITS(d128_infinity(sign != 0), d128_canonicalized(junkG), "infinity, junk G");
    }
}

static void test_nanPayloadRules(void) {
    const int64_t nanHi = INT64_C(0x1F) << 58;
    // Payload 10^33 - 1, the largest canonical one: kept bit for bit.
    const int64_t maxPayloadHi = INT64_C(0x0000314DC6448D93);
    const int64_t maxPayloadLo = INT64_C(0x38C15B09FFFFFFFF);
    D128 maxNan = d128_make(maxPayloadLo, nanHi | maxPayloadHi);
    CHECK(d128_isCanonical(maxNan), "NaN payload 10^33 - 1: isCanonical");
    BITS(maxNan, d128_canonicalized(maxNan), "NaN payload 10^33 - 1");

    // Payload 10^33 (oversized): reads as payload 0.
    D128 overNan = d128_make(maxPayloadLo + 1, nanHi | maxPayloadHi);
    CHECK(!d128_isCanonical(overNan), "NaN payload 10^33: isCanonical");
    BITS(D128_QNAN0, d128_canonicalized(overNan), "NaN payload 10^33");

    // Junk G6..G16 with a small payload: the junk drops, the payload stays.
    D128 junkG = d128_make(42, nanHi | (INT64_C(0x7FF) << 46));
    CHECK(!d128_isCanonical(junkG), "NaN junk G: isCanonical");
    BITS(d128_make(42, nanHi), d128_canonicalized(junkG), "NaN junk G");

    // The signaling bit and the sign survive canonicalization.
    const int64_t negSnanHi = (int64_t)UINT64_C(0xFE00000000000000);
    D128 sJunk = d128_make(7, negSnanHi | (INT64_C(0x7FF) << 46));
    D128 sCanon = d128_canonicalized(sJunk);
    CHECK(d128_isSignaling(sCanon) && d128_signFlag(sCanon), "-sNaN junk G: signaling and sign");
    BITS(d128_make(7, negSnanHi), sCanon, "-sNaN junk G");
}

static void test_bidIngressIsIdentity(void) {
    // bid128Decode and d128_from_bid128 take the words as they are, canonical or not
    // (the test vectors include explicit non-canonical operands); the operations
    // read them as d128_canonicalized does.
    static const int64_t PATTERNS[][2] = {
        {0x1, INT64_C(0x3040000000000000)}, // canonical 1
        {(int64_t)UINT64_C(0xDEADBEEF00000001), 0},
        {-1, 0},
        {99, (INT64_C(0x1E) << 58) | 0x55}, // infinity with junk T
    };
    int64_t caseB = caseBHi(1, 42, 0x1234), caseA = caseAHi(0, 12287, D128_HI64_COEFF_MASK);
    for (size_t i = 0; i < sizeof PATTERNS / sizeof PATTERNS[0]; i++) {
        int64_t lo = PATTERNS[i][0];
        int64_t hi = (i == 1) ? caseB : (i == 2) ? caseA : PATTERNS[i][1];
        BITS(d128_make(lo, hi), bid128Decode(hi, lo), "bid128Decode");
        BITS(d128_make(lo, hi), d128_from_bid128(fromLoHi_128_64x64(lo, hi)), "d128_from_bid128");
    }
}

int main(void) {
    test_identityOnCanonical();
    test_caseAOversizedIsZeroAtQuantum();
    test_caseBIsZeroAtQuantum();
    test_infinityWithJunkIsCanonicalInfinity();
    test_nanPayloadRules();
    test_bidIngressIsIdentity();
    return finish("test_d128_canonicalize");
}

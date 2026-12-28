// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Round-trip tests for d128_to_dpd128 / d128_from_dpd128, bit-exact known
// vectors in the dectest DPD hex format, and the hex parser itself.

#include "../../core/tests/core_test.h"
#include "D128CodecDpd.h"
#include "RosettaDialect.h"

static bool sameU128(U128 a, U128 b) { return a.dw0 == b.dw0 && a.dw1 == b.dw1; }

static void test_roundTrip_allCases(void) {
    const char *cases[][2] = {
        {"posZero_q0", "0"},
        {"negZero_q0", "-0"},
        {"posZero_q_neg1", "0.0"},
        {"posZero_q_neg2", "0.00"},
        {"posZero_q_min", "0E-6176"},
        {"posZero_q_max", "0E+6111"},
        {"negZero_q_min", "-0E-6176"},
        {"negZero_q_max", "-0E+6111"},
        {"one", "1"},
        {"negOne", "-1"},
        {"two", "2"},
        {"seven", "7"},
        {"oneDotZero", "1.0"},
        {"oneDotZeroZero", "1.00"},
        {"tenE5", "1E+5"},
        {"negTenE5", "-1E+5"},
        {"eight", "8"},
        {"nine", "9"},
        {"negEight", "-8"},
        {"negNine", "-9"},
        {"nineE100", "9E+100"},
        {"eightE_neg100", "8E-100"},
        {"threeDigits_999", "999"},
        {"threeDigits_100", "100"},
        {"eighteen_nines", "999999999999999999"},
        {"eighteen_ones", "111111111111111111"},
        {"nineteen_ones", "1111111111111111111"},
        {"thirtyThree_nines", "999999999999999999999999999999999"},
        {"max34_leadingSeven", "7999999999999999999999999999999999"},
        {"max34_leadingOne", "1234567890123456789012345678901234"},
        {"max34_leadingEight", "8000000000000000000000000000000000"},
        {"max34_leadingNine", "9999999999999999999999999999999999"},
        {"neg_max34_leadingNine", "-9999999999999999999999999999999999"},
        {"one_q_max", "1E+6111"},
        {"one_q_min", "1E-6176"},
        {"nineNines34_q_max", "9999999999999999999999999999999999E+6111"},
        {"neg_nineNines34_q_max", "-9999999999999999999999999999999999E+6111"},
        {"one_smallest_subnormal", "1E-6176"},
        {"posInfinity", "Infinity"},
        {"negInfinity", "-Infinity"},
        {"posQNaN", "NaN"},
        {"negQNaN", "-NaN"},
        {"posSNaN", "sNaN"},
        {"negSNaN", "-sNaN"},
        {"qnan_payload_1", "NaN1"},
        {"qnan_payload_12345", "NaN12345"},
        {"snan_payload_12345", "sNaN12345"},
        {"negQnan_payload_12345", "-NaN12345"},
        {"negSnan_payload_12345", "-sNaN12345"},
        {"qnan_payload_18digit", "NaN123456789012345678"},
        {"qnan_payload_19digit", "NaN1234567890123456789"},
        {"qnan_payload_max33digit", "NaN999999999999999999999999999999999"},
        {"snan_payload_max33digit", "sNaN999999999999999999999999999999999"},
        {"qnan_payload_leadingNine", "NaN900000000000000000000000000000000"},
        {"qnan_payload_leadingEight", "NaN800000000000000000000000000000000"},
        {"negQnan_payload_max33digit", "-NaN999999999999999999999999999999999"},
        {"digits_0123456789012345678", "123456789012345678"},
        {"digits_alternating_90", "909090909090909090909090909090909"},
        {"all_eights_34", "8888888888888888888888888888888888"},
        {"all_threes_34", "3333333333333333333333333333333333"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        D128 original = dec(cases[i][1]);
        D128 decoded = d128_from_dpd128(d128_to_dpd128(original));
        CHECK(d128_bitwiseEQ(decoded, original), "Round-trip mismatch for %s", cases[i][0]);
        // Cross-check classification flags survived (paranoia).
        CHECK(d128_isNaN(decoded) == d128_isNaN(original) && d128_isSignaling(decoded) == d128_isSignaling(original) &&
                  d128_isInfinite(decoded) == d128_isInfinite(original) && d128_isZero(decoded) == d128_isZero(original) &&
                  d128_signFlag(decoded) == d128_signFlag(original),
              "classification mismatch in %s", cases[i][0]);
        if (d128_isFiniteNonzero(original)) { CHECK(d128_qExp(decoded) == d128_qExp(original), "qExp mismatch in %s", cases[i][0]); }
        if (d128_isNaN(original)) {
            CHECK(sameU128(d128_nanPayload(decoded), d128_nanPayload(original)), "NaN payload mismatch in %s", cases[i][0]);
        }
    }
}

static void test_knownVectors(void) {
    const char *cases[][3] = {
        {"posZero_q0", "#22080000000000000000000000000000", "0"},
        {"negZero_q0", "#A2080000000000000000000000000000", "-0"},
        {"posInfinity", "#78000000000000000000000000000000", "Infinity"},
        {"negInfinity", "#F8000000000000000000000000000000", "-Infinity"},
        {"posQNaN", "#7C000000000000000000000000000000", "NaN"},
        {"negQNaN", "#FC000000000000000000000000000000", "-NaN"},
        {"posSNaN", "#7E000000000000000000000000000000", "sNaN"},
        {"negSNaN", "#FE000000000000000000000000000000", "-sNaN"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        U128 expected;
        if (!rd_parseDpdHex(cases[i][1], &expected)) {
            CHECK(false, "Failed to parse hex %s for %s", cases[i][1], cases[i][0]);
            continue;
        }
        // Decode the wire form, then parse the string spelling, and check they match.
        D128 parsed = dec(cases[i][2]);
        CHECK(d128_bitwiseEQ(d128_from_dpd128(expected), parsed), "decode vs. string-parse mismatch for %s", cases[i][0]);
        // Re-encode and check that we recover the same bits.
        CHECK(sameU128(d128_to_dpd128(parsed), expected), "re-encode mismatch for %s", cases[i][0]);
    }
}

static void test_parseDecTestHex_allCases(void) {
    const struct {
        const char *name;
        const char *input;
        bool accepted;
        int64_t expected[2];
    } cases[] = {
        {"zero", "#00000000000000000000000000000000", true, {(int64_t)0x0ULL, (int64_t)0x0ULL}},
        {"one", "#00000000000000000000000000000001", true, {(int64_t)0x1ULL, (int64_t)0x0ULL}},
        {"lowercase_hex", "#bc92000000000000000000000000abcd", true, {(int64_t)0xabcdULL, (int64_t)0xbc92000000000000ULL}},
        {"uppercase_hex", "#BC92000000000000000000000000ABCD", true, {(int64_t)0xabcdULL, (int64_t)0xbc92000000000000ULL}},
        {"mixed_case_hex", "#291a7e63609Fe32501E21199F946252B", true, {(int64_t)0x1e21199f946252bULL, (int64_t)0x291a7e63609fe325ULL}},
        {"all_ones", "#FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF", true, {(int64_t)0xffffffffffffffffULL, (int64_t)0xffffffffffffffffULL}},
        {"rejected_empty", "", false, {0, 0}},
        {"rejected_missing_hash", "00000000000000000000000000000000", false, {0, 0}},
        {"rejected_wrong_prefix", "$00000000000000000000000000000000", false, {0, 0}},
        {"rejected_too_short", "#0000000000000000000000000000000", false, {0, 0}},
        {"rejected_too_long", "#000000000000000000000000000000000", false, {0, 0}},
        {"rejected_brackets", "#[0000000000000000000000000000000]", false, {0, 0}},
        {"rejected_comma", "#0000000000000000,0000000000000000", false, {0, 0}},
        {"rejected_non_hex_char_first_half", "#0000000000000G000000000000000000", false, {0, 0}},
        {"rejected_non_hex_char_second_half", "#0000000000000000000000000000000G", false, {0, 0}},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        U128 got = {0, 0};
        bool ok = rd_parseDpdHex(cases[i].input, &got);
        CHECK(ok == cases[i].accepted && (!ok || (got.dw0 == cases[i].expected[0] && got.dw1 == cases[i].expected[1])),
              "parse result mismatch for %s", cases[i].name);
    }
}

int main(void) {
    test_roundTrip_allCases();
    test_knownVectors();
    test_parseDecTestHex_allCases();
    return finish("test_dpd128_round_trip");
}

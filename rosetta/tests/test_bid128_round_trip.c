// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Round-trip tests for d128_to_bid128 / d128_from_bid128, bit-exact known
// vectors in the Intel BID hex format, and the hex parser itself.

#include "../../core/tests/core_test.h"
#include "D128CodecBid.h"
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
        {"coeff_bit113_set", "10384593717069655257060992658440192"},
        {"eighteen_nines", "999999999999999999"},
        {"nineteen_ones", "1111111111111111111"},
        {"thirtyThree_nines", "999999999999999999999999999999999"},
        {"max34_nines", "9999999999999999999999999999999999"},
        {"neg_max34_nines", "-9999999999999999999999999999999999"},
        {"max34_q_max", "9999999999999999999999999999999999E+6111"},
        {"neg_max34_q_max", "-9999999999999999999999999999999999E+6111"},
        {"pi_34digits", "3.141592653589793238462643383279503"},
        {"e_34digits", "2.718281828459045235360287471352662"},
        {"varied_digits_34", "1234567890123456789012345678901234"},
        {"one_q_max", "1E+6111"},
        {"one_q_min", "1E-6176"},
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
        {"qnan_payload_leading_eight", "NaN800000000000000000000000000000000"},
        {"qnan_payload_leading_nine", "NaN900000000000000000000000000000000"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        D128 original = dec(cases[i][1]);
        D128 decoded = d128_from_bid128(d128_to_bid128(original));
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
        {"posZero_q0", "[30400000000000000000000000000000]", "0"},
        {"negZero_q0", "[B0400000000000000000000000000000]", "-0"},
        {"posOne_q0", "[30400000000000000000000000000001]", "1"},
        {"negOne_q0", "[B0400000000000000000000000000001]", "-1"},
        {"posInfinity", "[78000000000000000000000000000000]", "Infinity"},
        {"negInfinity", "[F8000000000000000000000000000000]", "-Infinity"},
        {"posQNaN", "[7C000000000000000000000000000000]", "NaN"},
        {"negQNaN", "[FC000000000000000000000000000000]", "-NaN"},
        {"posSNaN", "[7E000000000000000000000000000000]", "sNaN"},
        {"negSNaN", "[FE000000000000000000000000000000]", "-sNaN"},
        {"posOne_q0_commaForm", "[3040000000000000,0000000000000001]", "1"},
        {"qnan_payload_1", "[7C000000000000000000000000000001]", "NaN1"},
        {"snan_payload_12345", "[7E000000000000000000000000003039]", "sNaN12345"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        U128 expected;
        if (!rd_parseBidHex(cases[i][1], &expected)) {
            CHECK(false, "Failed to parse hex %s for %s", cases[i][1], cases[i][0]);
            continue;
        }
        // Decode the wire form, then parse the string spelling, and check they match.
        D128 parsed = dec(cases[i][2]);
        CHECK(d128_bitwiseEQ(d128_from_bid128(expected), parsed), "decode vs. string-parse mismatch for %s", cases[i][0]);
        // Re-encode and check that we recover the same bits.
        CHECK(sameU128(d128_to_bid128(parsed), expected), "re-encode mismatch for %s", cases[i][0]);
    }
}

static void test_parseIntelHex_allCases(void) {
    const struct {
        const char *name;
        const char *input;
        bool accepted;
        int64_t expected[2];
    } cases[] = {
        {"zero_single", "[00000000000000000000000000000000]", true, {(int64_t)0x0ULL, (int64_t)0x0ULL}},
        {"zero_comma", "[0000000000000000,0000000000000000]", true, {(int64_t)0x0ULL, (int64_t)0x0ULL}},
        {"one_single", "[00000000000000000000000000000001]", true, {(int64_t)0x1ULL, (int64_t)0x0ULL}},
        {"one_comma", "[0000000000000000,0000000000000001]", true, {(int64_t)0x1ULL, (int64_t)0x0ULL}},
        {"lowercase_hex", "[bc92000000000000,0000000000000000]", true, {(int64_t)0x0ULL, (int64_t)0xbc92000000000000ULL}},
        {"uppercase_hex", "[BC92000000000000,0000000000000000]", true, {(int64_t)0x0ULL, (int64_t)0xbc92000000000000ULL}},
        {"mixed_case_hex", "[291a7e63609Fe325,01E21199F946252B]", true, {(int64_t)0x1e21199f946252bULL, (int64_t)0x291a7e63609fe325ULL}},
        {"all_ones", "[FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF]", true, {(int64_t)0xffffffffffffffffULL, (int64_t)0xffffffffffffffffULL}},
        {"rejected_empty", "", false, {0, 0}},
        {"rejected_missing_open", "30400000000000000000000000000000]", false, {0, 0}},
        {"rejected_missing_close", "[30400000000000000000000000000000", false, {0, 0}},
        {"rejected_no_brackets", "30400000000000000000000000000000", false, {0, 0}},
        {"rejected_too_short", "[3040000000000000000000000000000]", false, {0, 0}},
        {"rejected_too_long", "[304000000000000000000000000000000]", false, {0, 0}},
        {"rejected_comma_wrong_pos", "[304000000000000,00000000000000000]", false, {0, 0}},
        {"rejected_non_hex_char", "[30400000000000G00000000000000000]", false, {0, 0}},
        {"rejected_non_hex_comma_form", "[3040000000000000,000000000000000G]", false, {0, 0}},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        U128 got = {0, 0};
        bool ok = rd_parseBidHex(cases[i].input, &got);
        CHECK(ok == cases[i].accepted && (!ok || (got.dw0 == cases[i].expected[0] && got.dw1 == cases[i].expected[1])),
              "parse result mismatch for %s", cases[i].name);
    }
}

int main(void) {
    test_roundTrip_allCases();
    test_knownVectors();
    test_parseIntelHex_allCases();
    return finish("test_bid128_round_trip");
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// finalize_256: the 256-bit coefficient entry (delegation to the 128-bit path
// when hi == 0, truncation of 39+ digit coefficients), rendered in the
// coefficient-exponent style.

#include "core_test.h"
#include "Finalize.h"

static void test_testRoundAndFinalize256(void) {
    const struct {
        const char *tag;
        bool sign;
        int qExpIn;
        int64_t c[4];
        Residue residueIn;
        Round rounding;
        const char *expected;
    } tcs[] = {
        {"delegate_one_e1", false, 1, {(int64_t)0x1ULL, (int64_t)0x0ULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1E+1"},
        {"delegate_max34", false, 0, {(int64_t)0xde825cd07e96aff2ULL, (int64_t)0x3cde6fff9732ULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1234567890123456789012345678901234E+0"},
        {"delegate_38digit_trunc", false, 0, {(int64_t)0xc4499050de38f34eULL, (int64_t)0x949b0f6f0023313ULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1234567890123456789012345678901235E+4"},
        {"trunc_5_exact", false, 0, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E+5"},
        {"trunc_half_even", false, 0, {(int64_t)0x98a22400000c350ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E+5"},
        {"trunc_half_odd", false, 0, {(int64_t)0x98a2240000249f0ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000002E+5"},
        {"trunc_lthalf", false, 0, {(int64_t)0x98a224000000001ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E+5"},
        {"trunc_gthalf", false, 0, {(int64_t)0x98a224000011170ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000001E+5"},
        {"trunc_half_tta", false, 0, {(int64_t)0x98a22400000c350ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_AWAY, "1000000000000000000000000000000001E+5"},
        {"trunc_gthalf_tz", false, 0, {(int64_t)0x98a224000011170ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_ZERO, "1000000000000000000000000000000000E+5"},
        {"trunc_merge_inbound_gthalf", false, 0, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E+5"},
        {"trunc_merge_half_half", false, 0, {(int64_t)0x98a22400000c350ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_HALF, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000001E+5"},
        {"trunc_merge_half_lthalf", false, 0, {(int64_t)0x98a22400000c350ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000001E+5"},
        {"trunc_50digit", false, 0, {(int64_t)0xf8c7f196ce3f0ad2ULL, (int64_t)0xaaf83ca15026747aULL, (int64_t)0x8727f6369ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1234567890123456789012345678901235E+16"},
        {"trunc_77digit_max", false, 0, {(int64_t)0xffffffffffffffffULL, (int64_t)0xaa987b6e6fd29fffULL, (int64_t)0x49ef0eb713f39ebeULL, (int64_t)0xdd15fe86affad912ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E+44"},
        {"rollover_via_trunc_gthalf", false, 0, {(int64_t)0x5f65567fffffffffULL, (int64_t)0xf050fe938943acc4ULL, (int64_t)0x2ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E+6"},
        {"rollover_40digit", false, 0, {(int64_t)0xb9f560ffffffffffULL, (int64_t)0x6329f1c35ca4bfabULL, (int64_t)0x1dULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E+7"},
        {"overflow_39digit_tte", false, 6111, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "Infinity"},
        {"overflow_39digit_neg_tte", true, 6111, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "-Infinity"},
        {"overflow_39digit_tz", false, 6111, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_ZERO, "9999999999999999999999999999999999E+6111"},
        {"overflow_39digit_tp_pos", false, 6111, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_POSITIVE, "Infinity"},
        {"overflow_39digit_tp_neg", true, 6111, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_POSITIVE, "-9999999999999999999999999999999999E+6111"},
        {"overflow_39digit_tn_pos", false, 6111, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_NEGATIVE, "9999999999999999999999999999999999E+6111"},
        {"overflow_39digit_tn_neg", true, 6111, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_NEGATIVE, "-Infinity"},
        {"overflow_via_rollover", false, 6106, {(int64_t)0x5f65567fffffffffULL, (int64_t)0xf050fe938943acc4ULL, (int64_t)0x2ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "Infinity"},
        {"underflow_39digit_subnormal", false, -6216, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "0E-6176"},
        {"underflow_at_qtiny", false, -6181, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E-6176"},
        {"underflow_40digit", false, -6217, {(int64_t)0x5f65568000000000ULL, (int64_t)0xf050fe938943acc4ULL, (int64_t)0x2ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "0E-6176"},
        {"swamped_39digit", false, -7000, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "0E-6176"},
        {"swamped_39digit_tta", false, -7000, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_AWAY, "0E-6176"},
        {"swamped_39digit_tp_pos", false, -7000, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_POSITIVE, "1E-6176"},
        {"swamped_39digit_tn_pos", false, -7000, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_NEGATIVE, "0E-6176"},
        {"swamped_39digit_tp_neg", true, -7000, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_POSITIVE, "-0E-6176"},
        {"swamped_39digit_tn_neg", true, -7000, {(int64_t)0x98a224000000000ULL, (int64_t)0x4b3b4ca85a86c47aULL, (int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_NEGATIVE, "-1E-6176"},
    };
    for (size_t i = 0; i < sizeof tcs / sizeof tcs[0]; i++) {
        U256 c = {tcs[i].c[0], tcs[i].c[1], tcs[i].c[2], tcs[i].c[3]};
        D128 r = finalize_256_ctxnull(tcs[i].sign, tcs[i].qExpIn, c, tcs[i].residueIn, tcs[i].rounding, NULL);
        CHECK(strcmp(fmt(r, FORMAT_COEFFICIENT_QEXP), tcs[i].expected) == 0, "%s: got %s", tcs[i].tag, fmt(r, FORMAT_COEFFICIENT_QEXP));
        if (tcs[i].rounding != ROUND_TIES_TO_EVEN) { continue; }
        D128 q = finalize_256_ctxnull(tcs[i].sign, tcs[i].qExpIn, c, tcs[i].residueIn, ROUND_TIES_TO_EVEN, NULL);
        CHECK(strcmp(fmt(q, FORMAT_COEFFICIENT_QEXP), tcs[i].expected) == 0, "%s (quiet): got %s", tcs[i].tag, fmt(q, FORMAT_COEFFICIENT_QEXP));
    }
}

int main(void) {
    test_testRoundAndFinalize256();
    return finish("test_round_and_finalize256");
}

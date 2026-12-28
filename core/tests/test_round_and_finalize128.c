// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// finalize_128: rounding, precision truncation, rollover, clamping, overflow
// and underflow of a sign / qExp / 128-bit coefficient / residue, rendered in
// the coefficient-exponent style.

#include "core_test.h"
#include "Finalize.h"

static void test_testRoundAndFinalize128(void) {
    const struct {
        const char *tag;
        bool sign;
        int qExpIn;
        int64_t coeff[2];
        Residue residueIn;
        Round rounding;
        const char *expected;
    } tcs[] = {
        {"zero", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "0E+0"},
        {"neg_zero", true, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "-0E+0"},
        {"one_e1", false, 1, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1E+1"},
        {"neg_two_em2", true, -2, {(int64_t)0x2ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "-2E-2"},
        {"max34_digits", false, 0, {(int64_t)0xde825cd07e96aff2ULL, (int64_t)0x3cde6fff9732ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1234567890123456789012345678901234E+0"},
        {"qExp_at_eMax", false, 6111, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1E+6111"},
        {"qExp_at_qTiny", false, -6176, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1E-6176"},
        {"zero_lthalf_tte", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TIES_TO_EVEN, "0E+0"},
        {"zero_half_tte", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_HALF, ROUND_TIES_TO_EVEN, "0E+0"},
        {"zero_gthalf_tte", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TIES_TO_EVEN, "1E+0"},
        {"zero_lthalf_tta", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TIES_TO_AWAY, "0E+0"},
        {"zero_half_tta", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_HALF, ROUND_TIES_TO_AWAY, "1E+0"},
        {"zero_gthalf_tta", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TIES_TO_AWAY, "1E+0"},
        {"zero_lthalf_tz", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TOWARD_ZERO, "0E+0"},
        {"zero_half_tz", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_HALF, ROUND_TOWARD_ZERO, "0E+0"},
        {"zero_gthalf_tz", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TOWARD_ZERO, "0E+0"},
        {"zero_lthalf_tp_pos", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TOWARD_POSITIVE, "1E+0"},
        {"zero_half_tp_pos", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_HALF, ROUND_TOWARD_POSITIVE, "1E+0"},
        {"zero_gthalf_tp_pos", false, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TOWARD_POSITIVE, "1E+0"},
        {"zero_lthalf_tp_neg", true, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TOWARD_POSITIVE, "-0E+0"},
        {"zero_half_tp_neg", true, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_HALF, ROUND_TOWARD_POSITIVE, "-0E+0"},
        {"zero_gthalf_tp_neg", true, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TOWARD_POSITIVE, "-0E+0"},
        {"zero_lthalf_tn_neg", true, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TOWARD_NEGATIVE, "-1E+0"},
        {"zero_gthalf_tn_neg", true, 0, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TOWARD_NEGATIVE, "-1E+0"},
        {"zero_qexp_pos", false, 5, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "0E+5"},
        {"zero_qexp_neg", false, -5, {(int64_t)0x0ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "0E-5"},
        {"c2_lthalf_tte", false, 0, {(int64_t)0x2ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TIES_TO_EVEN, "2E+0"},
        {"c2_half_tte", false, 0, {(int64_t)0x2ULL, (int64_t)0x0ULL}, RESIDUE_HALF, ROUND_TIES_TO_EVEN, "2E+0"},
        {"c2_gthalf_tte", false, 0, {(int64_t)0x2ULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TIES_TO_EVEN, "3E+0"},
        {"c3_lthalf_tte", false, 0, {(int64_t)0x3ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TIES_TO_EVEN, "3E+0"},
        {"c3_half_tte", false, 0, {(int64_t)0x3ULL, (int64_t)0x0ULL}, RESIDUE_HALF, ROUND_TIES_TO_EVEN, "4E+0"},
        {"c3_gthalf_tte", false, 0, {(int64_t)0x3ULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TIES_TO_EVEN, "4E+0"},
        {"c2_half_tta", false, 0, {(int64_t)0x2ULL, (int64_t)0x0ULL}, RESIDUE_HALF, ROUND_TIES_TO_AWAY, "3E+0"},
        {"c3_gthalf_tz", false, 0, {(int64_t)0x3ULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TOWARD_ZERO, "3E+0"},
        {"trunc_half_even", false, 0, {(int64_t)0xb117a024f1e2df79ULL, (int64_t)0x260b05ffbe7fcULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1234567890123456789012345678901234E+1"},
        {"trunc_half_odd", false, 0, {(int64_t)0xb117a024f1e2df83ULL, (int64_t)0x260b05ffbe7fcULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1234567890123456789012345678901236E+1"},
        {"trunc_lthalf", false, 0, {(int64_t)0xb117a024f1e2df75ULL, (int64_t)0x260b05ffbe7fcULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1234567890123456789012345678901234E+1"},
        {"trunc_gthalf", false, 0, {(int64_t)0xb117a024f1e2df7bULL, (int64_t)0x260b05ffbe7fcULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1234567890123456789012345678901235E+1"},
        {"trunc_merge_inbound", false, 0, {(int64_t)0xb117a024f1e2df74ULL, (int64_t)0x260b05ffbe7fcULL}, RESIDUE_GT_HALF, ROUND_TIES_TO_EVEN, "1234567890123456789012345678901234E+1"},
        {"trunc_merge_half_half", false, 0, {(int64_t)0xb117a024f1e2df79ULL, (int64_t)0x260b05ffbe7fcULL}, RESIDUE_HALF, ROUND_TIES_TO_EVEN, "1234567890123456789012345678901235E+1"},
        {"trunc_half_even_tta", false, 0, {(int64_t)0xb117a024f1e2df79ULL, (int64_t)0x260b05ffbe7fcULL}, RESIDUE_EXACT, ROUND_TIES_TO_AWAY, "1234567890123456789012345678901235E+1"},
        {"rollover_gthalf", false, 0, {(int64_t)0x378d8e63ffffffffULL, (int64_t)0x1ed09bead87c0ULL}, RESIDUE_GT_HALF, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E+1"},
        {"rollover_half", false, 0, {(int64_t)0x378d8e63ffffffffULL, (int64_t)0x1ed09bead87c0ULL}, RESIDUE_HALF, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E+1"},
        {"rollover_via_trunc", false, 0, {(int64_t)0x2b878fe7ffffffffULL, (int64_t)0x13426172c74d82ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E+2"},
        {"no_rollover_lthalf", false, 0, {(int64_t)0x378d8e63ffffffffULL, (int64_t)0x1ed09bead87c0ULL}, RESIDUE_LT_HALF, ROUND_TIES_TO_EVEN, "9999999999999999999999999999999999E+0"},
        {"clamp_3digit", false, 6113, {(int64_t)0x7bULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "12300E+6111"},
        {"clamp_1digit", false, 6112, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "10E+6111"},
        {"clamp_33digit", false, 6112, {(int64_t)0x38c15b09ffffffffULL, (int64_t)0x314dc6448d93ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "9999999999999999999999999999999990E+6111"},
        {"at_max_34digit", false, 6111, {(int64_t)0x38c15b0a00000000ULL, (int64_t)0x314dc6448d93ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1000000000000000000000000000000000E+6111"},
        {"overflow_tte", false, 6112, {(int64_t)0x38c15b0a00000000ULL, (int64_t)0x314dc6448d93ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "Infinity"},
        {"overflow_neg_tte", true, 6112, {(int64_t)0x38c15b0a00000000ULL, (int64_t)0x314dc6448d93ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "-Infinity"},
        {"overflow_tz", false, 6112, {(int64_t)0x38c15b0a00000000ULL, (int64_t)0x314dc6448d93ULL}, RESIDUE_EXACT, ROUND_TOWARD_ZERO, "9999999999999999999999999999999999E+6111"},
        {"overflow_tp_pos", false, 6112, {(int64_t)0x38c15b0a00000000ULL, (int64_t)0x314dc6448d93ULL}, RESIDUE_EXACT, ROUND_TOWARD_POSITIVE, "Infinity"},
        {"overflow_tp_neg", true, 6112, {(int64_t)0x38c15b0a00000000ULL, (int64_t)0x314dc6448d93ULL}, RESIDUE_EXACT, ROUND_TOWARD_POSITIVE, "-9999999999999999999999999999999999E+6111"},
        {"overflow_tn_pos", false, 6112, {(int64_t)0x38c15b0a00000000ULL, (int64_t)0x314dc6448d93ULL}, RESIDUE_EXACT, ROUND_TOWARD_NEGATIVE, "9999999999999999999999999999999999E+6111"},
        {"overflow_tn_neg", true, 6112, {(int64_t)0x38c15b0a00000000ULL, (int64_t)0x314dc6448d93ULL}, RESIDUE_EXACT, ROUND_TOWARD_NEGATIVE, "-Infinity"},
        {"overflow_via_rollover", false, 6111, {(int64_t)0x378d8e63ffffffffULL, (int64_t)0x1ed09bead87c0ULL}, RESIDUE_GT_HALF, ROUND_TIES_TO_EVEN, "Infinity"},
        {"ub_lthalf_tte", false, -6177, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "0E-6176"},
        {"ub_half_tte", false, -6177, {(int64_t)0x5ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "0E-6176"},
        {"ub_half_tta", false, -6177, {(int64_t)0x5ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_AWAY, "1E-6176"},
        {"ub_gthalf_tte", false, -6177, {(int64_t)0x6ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1E-6176"},
        {"ub_lthalf_tp_pos", false, -6177, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TOWARD_POSITIVE, "1E-6176"},
        {"ub_lthalf_tn_pos", false, -6177, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TOWARD_NEGATIVE, "0E-6176"},
        {"sub_exact", false, -6177, {(int64_t)0xaULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1E-6176"},
        {"sub_half_odd", false, -6177, {(int64_t)0xfULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "2E-6176"},
        {"sub_half_even", false, -6177, {(int64_t)0x19ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "2E-6176"},
        {"sub_lthalf", false, -6177, {(int64_t)0xbULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "1E-6176"},
        {"sub_gthalf", false, -6177, {(int64_t)0x13ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "2E-6176"},
        {"sub_merge_residue", false, -6177, {(int64_t)0xaULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TIES_TO_EVEN, "1E-6176"},
        {"sub_rollover", false, -6177, {(int64_t)0x63ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "10E-6176"},
        {"swamp_tte", false, -6200, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, "0E-6176"},
        {"swamp_lthalf_tte", false, -6200, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_LT_HALF, ROUND_TIES_TO_EVEN, "0E-6176"},
        {"swamp_gthalf_tte", false, -6200, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_GT_HALF, ROUND_TIES_TO_EVEN, "0E-6176"},
        {"swamp_tp_pos", false, -6200, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_POSITIVE, "1E-6176"},
        {"swamp_tn_pos", false, -6200, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_NEGATIVE, "0E-6176"},
        {"swamp_tp_neg", true, -6200, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_POSITIVE, "-0E-6176"},
        {"swamp_tn_neg", true, -6200, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_NEGATIVE, "-1E-6176"},
        {"swamp_tz", false, -6200, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TOWARD_ZERO, "0E-6176"},
        {"swamp_tta", false, -6200, {(int64_t)0x1ULL, (int64_t)0x0ULL}, RESIDUE_EXACT, ROUND_TIES_TO_AWAY, "0E-6176"},
    };
    for (size_t i = 0; i < sizeof tcs / sizeof tcs[0]; i++) {
        U128 c = {tcs[i].coeff[0], tcs[i].coeff[1]};
        D128 r = finalize_128_ctxnull(tcs[i].sign, tcs[i].qExpIn, c, tcs[i].residueIn, tcs[i].rounding, NULL);
        CHECK(strcmp(fmt(r, FORMAT_COEFFICIENT_QEXP), tcs[i].expected) == 0, "%s: got %s", tcs[i].tag, fmt(r, FORMAT_COEFFICIENT_QEXP));
        if (tcs[i].rounding != ROUND_TIES_TO_EVEN) { continue; }
        D128 q = finalize_128_quiet(tcs[i].sign, tcs[i].qExpIn, c, tcs[i].residueIn);
        CHECK(strcmp(fmt(q, FORMAT_COEFFICIENT_QEXP), tcs[i].expected) == 0, "%s (quiet): got %s", tcs[i].tag, fmt(q, FORMAT_COEFFICIENT_QEXP));
    }
}

int main(void) {
    test_testRoundAndFinalize128();
    return finish("test_round_and_finalize128");
}

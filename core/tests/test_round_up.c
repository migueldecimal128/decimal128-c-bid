// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// needsRoundUp over every rounding direction × residue × parity × sign.

#include "core_test.h"
#include "Round.h"

static void test_ulpBiasCase(void) {
    const struct {
        Round rounding;
        Residue residue;
        int lsdw;
        bool sign;
        bool expectedRoundUp;
    } cases[] = {
        {ROUND_TIES_TO_EVEN, RESIDUE_HALF, 0, false, false},
        {ROUND_TIES_TO_EVEN, RESIDUE_HALF, 2, true, false},
        {ROUND_TIES_TO_EVEN, RESIDUE_HALF, 5, false, true},
        {ROUND_TIES_TO_EVEN, RESIDUE_HALF, 7, true, true},
        {ROUND_TIES_TO_EVEN, RESIDUE_LT_HALF, 4, false, false},
        {ROUND_TIES_TO_EVEN, RESIDUE_LT_HALF, 6, true, false},
        {ROUND_TIES_TO_EVEN, RESIDUE_LT_HALF, 9, false, false},
        {ROUND_TIES_TO_EVEN, RESIDUE_LT_HALF, 1, true, false},
        {ROUND_TIES_TO_EVEN, RESIDUE_GT_HALF, 0, false, true},
        {ROUND_TIES_TO_EVEN, RESIDUE_GT_HALF, 2, true, true},
        {ROUND_TIES_TO_EVEN, RESIDUE_GT_HALF, 9, false, true},
        {ROUND_TIES_TO_EVEN, RESIDUE_GT_HALF, 1, true, true},
        {ROUND_TIES_TO_EVEN, RESIDUE_EXACT, 4, false, false},
        {ROUND_TIES_TO_EVEN, RESIDUE_EXACT, 6, true, false},
        {ROUND_TIES_TO_EVEN, RESIDUE_EXACT, 1, false, false},
        {ROUND_TIES_TO_EVEN, RESIDUE_EXACT, 3, true, false},
        {ROUND_TIES_TO_AWAY, RESIDUE_HALF, 8, false, true},
        {ROUND_TIES_TO_AWAY, RESIDUE_HALF, 0, true, true},
        {ROUND_TIES_TO_AWAY, RESIDUE_HALF, 7, false, true},
        {ROUND_TIES_TO_AWAY, RESIDUE_HALF, 9, true, true},
        {ROUND_TIES_TO_AWAY, RESIDUE_LT_HALF, 2, false, false},
        {ROUND_TIES_TO_AWAY, RESIDUE_LT_HALF, 4, true, false},
        {ROUND_TIES_TO_AWAY, RESIDUE_LT_HALF, 1, false, false},
        {ROUND_TIES_TO_AWAY, RESIDUE_LT_HALF, 3, true, false},
        {ROUND_TIES_TO_AWAY, RESIDUE_GT_HALF, 6, false, true},
        {ROUND_TIES_TO_AWAY, RESIDUE_GT_HALF, 8, true, true},
        {ROUND_TIES_TO_AWAY, RESIDUE_GT_HALF, 1, false, true},
        {ROUND_TIES_TO_AWAY, RESIDUE_GT_HALF, 3, true, true},
        {ROUND_TIES_TO_AWAY, RESIDUE_EXACT, 2, false, false},
        {ROUND_TIES_TO_AWAY, RESIDUE_EXACT, 4, true, false},
        {ROUND_TIES_TO_AWAY, RESIDUE_EXACT, 3, false, false},
        {ROUND_TIES_TO_AWAY, RESIDUE_EXACT, 5, true, false},
        {ROUND_TOWARD_ZERO, RESIDUE_HALF, 6, false, false},
        {ROUND_TOWARD_ZERO, RESIDUE_HALF, 8, true, false},
        {ROUND_TOWARD_ZERO, RESIDUE_HALF, 9, false, false},
        {ROUND_TOWARD_ZERO, RESIDUE_HALF, 1, true, false},
        {ROUND_TOWARD_ZERO, RESIDUE_LT_HALF, 0, false, false},
        {ROUND_TOWARD_ZERO, RESIDUE_LT_HALF, 2, true, false},
        {ROUND_TOWARD_ZERO, RESIDUE_LT_HALF, 3, false, false},
        {ROUND_TOWARD_ZERO, RESIDUE_LT_HALF, 5, true, false},
        {ROUND_TOWARD_ZERO, RESIDUE_GT_HALF, 4, false, false},
        {ROUND_TOWARD_ZERO, RESIDUE_GT_HALF, 6, true, false},
        {ROUND_TOWARD_ZERO, RESIDUE_GT_HALF, 3, false, false},
        {ROUND_TOWARD_ZERO, RESIDUE_GT_HALF, 5, true, false},
        {ROUND_TOWARD_ZERO, RESIDUE_EXACT, 8, false, false},
        {ROUND_TOWARD_ZERO, RESIDUE_EXACT, 0, true, false},
        {ROUND_TOWARD_ZERO, RESIDUE_EXACT, 5, false, false},
        {ROUND_TOWARD_ZERO, RESIDUE_EXACT, 7, true, false},
        {ROUND_TOWARD_POSITIVE, RESIDUE_HALF, 2, false, true},
        {ROUND_TOWARD_POSITIVE, RESIDUE_HALF, 4, true, false},
        {ROUND_TOWARD_POSITIVE, RESIDUE_HALF, 1, false, true},
        {ROUND_TOWARD_POSITIVE, RESIDUE_HALF, 3, true, false},
        {ROUND_TOWARD_POSITIVE, RESIDUE_LT_HALF, 6, false, true},
        {ROUND_TOWARD_POSITIVE, RESIDUE_LT_HALF, 8, true, false},
        {ROUND_TOWARD_POSITIVE, RESIDUE_LT_HALF, 5, false, true},
        {ROUND_TOWARD_POSITIVE, RESIDUE_LT_HALF, 7, true, false},
        {ROUND_TOWARD_POSITIVE, RESIDUE_GT_HALF, 0, false, true},
        {ROUND_TOWARD_POSITIVE, RESIDUE_GT_HALF, 0, true, false},
        {ROUND_TOWARD_POSITIVE, RESIDUE_GT_HALF, 5, false, true},
        {ROUND_TOWARD_POSITIVE, RESIDUE_GT_HALF, 7, true, false},
        {ROUND_TOWARD_POSITIVE, RESIDUE_EXACT, 0, false, false},
        {ROUND_TOWARD_POSITIVE, RESIDUE_EXACT, 0, true, false},
        {ROUND_TOWARD_POSITIVE, RESIDUE_EXACT, 7, false, false},
        {ROUND_TOWARD_POSITIVE, RESIDUE_EXACT, 9, true, false},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_HALF, 0, false, false},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_HALF, 0, true, true},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_HALF, 3, false, false},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_HALF, 5, true, true},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_LT_HALF, 0, false, false},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_LT_HALF, 0, true, true},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_LT_HALF, 7, false, false},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_LT_HALF, 9, true, true},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_GT_HALF, 0, false, false},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_GT_HALF, 0, true, true},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_GT_HALF, 7, false, false},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_GT_HALF, 9, true, true},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_EXACT, 0, false, false},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_EXACT, 0, true, false},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_EXACT, 9, false, false},
        {ROUND_TOWARD_NEGATIVE, RESIDUE_EXACT, 1, true, false},
        // roundAwayFromZero (GDAS round-up): up on any nonzero residue, either sign
        {ROUND_AWAY_FROM_ZERO, RESIDUE_LT_HALF, 0, false, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_LT_HALF, 3, true, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_LT_HALF, 5, false, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_LT_HALF, 8, true, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_HALF, 0, false, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_HALF, 3, true, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_HALF, 5, false, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_HALF, 8, true, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_GT_HALF, 0, false, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_GT_HALF, 3, true, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_GT_HALF, 5, false, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_GT_HALF, 8, true, true},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_EXACT, 0, false, false},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_EXACT, 3, true, false},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_EXACT, 5, false, false},
        {ROUND_AWAY_FROM_ZERO, RESIDUE_EXACT, 8, true, false},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        bool isOdd = (cases[i].lsdw & 1) != 0;
        CHECK(needsRoundUp(cases[i].rounding, cases[i].sign, isOdd, cases[i].residue) == cases[i].expectedRoundUp,
              "rounding %d residue %d sign:%d lsb:%d", (int)cases[i].rounding, (int)cases[i].residue, cases[i].sign, cases[i].lsdw);
    }
}

int main(void) {
    test_ulpBiasCase();
    return finish("test_round_up");
}

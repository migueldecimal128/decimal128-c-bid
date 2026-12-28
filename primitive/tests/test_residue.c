// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include <stdio.h>

#include "Residue.h"

// Residue conformance (D17): the (round << 1) | sticky encoding, and the
// single-discarded-digit map (0 -> EXACT, 1-4 -> LT_HALF, 5 -> HALF,
// 6-9 -> GT_HALF). No GMP needed (hardcoded cases).
static int failures = 0;
#define CHECK(cond, ...)                                          \
    do {                                                          \
        if (!(cond)) {                                            \
            failures++;                                           \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);  \
            fprintf(stderr, __VA_ARGS__);                         \
            fprintf(stderr, "\n");                                \
        }                                                         \
    } while (0)

static void test_encodingValuesAreFrozen(void) {
    CHECK(RESIDUE_EXACT == 0, "EXACT");
    CHECK(RESIDUE_LT_HALF == 1, "LT_HALF");
    CHECK(RESIDUE_HALF == 2, "HALF");
    CHECK(RESIDUE_GT_HALF == 3, "GT_HALF");
}

static void test_fromDecimalDigit_mapsEachDigit(void) {
    CHECK(residueFromDecimalDigit(0) == RESIDUE_EXACT, "digit 0");
    CHECK(residueFromDecimalDigit(1) == RESIDUE_LT_HALF, "digit 1");
    CHECK(residueFromDecimalDigit(4) == RESIDUE_LT_HALF, "digit 4");
    CHECK(residueFromDecimalDigit(5) == RESIDUE_HALF, "digit 5");
    CHECK(residueFromDecimalDigit(6) == RESIDUE_GT_HALF, "digit 6");
    CHECK(residueFromDecimalDigit(9) == RESIDUE_GT_HALF, "digit 9");
}

int main(void) {
    test_encodingValuesAreFrozen();
    test_fromDecimalDigit_mapsEachDigit();
    if (failures == 0) {
        printf("residue: all checks passed\n");
        return 0;
    }
    fprintf(stderr, "residue: %d failure(s)\n", failures);
    return 1;
}

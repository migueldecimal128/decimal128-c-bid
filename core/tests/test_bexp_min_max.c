// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Exhaustively verifies that calcBExpMin / calcBExpMax match the true
// floor/ceil values computed via double arithmetic, for every combination of
// bitLen in 0...255 and qExp in -7000...7000, and that the resulting interval
// width is always 0 or 1.

#include <math.h>

#include "core_test.h"
#include "BExpMinMax.h"

static const double LOG2_10_DOUBLE = 3.32192809488736234787;

static int trueBExpMin(int bitLen, int qExp) {
    if (bitLen == 0) { return 0; }
    return (int)floor((double)(bitLen - 1) + (double)qExp * LOG2_10_DOUBLE);
}

static int trueBExpMax(int bitLen, int qExp) {
    if (bitLen == 0) { return 0; }
    return (int)ceil((double)bitLen + (double)qExp * LOG2_10_DOUBLE) - 1;
}

// 256 x 14,001 cases.
static void test_exhaustive(void) {
    for (int bitLen = 0; bitLen <= 255; bitLen++) {
        for (int qExp = -7000; qExp <= 7000; qExp++) {
            int mn = calcBExpMin(bitLen, qExp), mx = calcBExpMax(bitLen, qExp);
            CHECK(mn == trueBExpMin(bitLen, qExp), "bExpMin mismatch at bitLen=%d qExp=%d", bitLen, qExp);
            CHECK(mx == trueBExpMax(bitLen, qExp), "bExpMax mismatch at bitLen=%d qExp=%d", bitLen, qExp);
            CHECK(mx - mn == 0 || mx - mn == 1, "delta out of range at bitLen=%d qExp=%d", bitLen, qExp);
        }
    }
}

int main(void) {
    test_exhaustive();
    return finish("test_bexp_min_max");
}

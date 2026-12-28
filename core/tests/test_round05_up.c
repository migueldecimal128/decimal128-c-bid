// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// round05Up_fromTowardZero: the last-digit fix that turns a toward-zero result
// into the round-05up result.

#include "core_test.h"
#include "Round05Up.h"
#include "U128Arith.h"

// The toward-zero result gains one unit only when it is inexact and its last
// digit is 0 or 5, either sign.
static void test_round05UpLastDigit(void) {
    const struct {
        int64_t coeff;
        bool sign;
        bool inexact;
        bool expectedUp;
    } cases[] = {
        {0, false, true, true},
        {5, true, true, true},
        {10, true, true, true},
        {15, false, true, true},
        {1, false, true, false},
        {4, true, true, false},
        {6, false, true, false},
        {9, true, true, false},
        {0, false, false, false},
        {5, true, false, false},
        {10, true, false, false},
        {15, false, false, false},
        {1, false, false, false},
        {4, true, false, false},
        {6, false, false, false},
        {9, true, false, false},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        D128 t = d128_fromSignQExpCoeff(cases[i].sign, -3, fromLoHi_128_64x64(cases[i].coeff, 0));
        D128 r = round05Up_fromTowardZero(t, cases[i].inexact);
        int64_t expected = cases[i].coeff + ((cases[i].expectedUp) ? 1 : 0);
        CHECK(d128_bitwiseEQ(r, d128_fromSignQExpCoeff(cases[i].sign, -3, fromLoHi_128_64x64(expected, 0))),
              "case %zu", i);
    }
}

// The last-digit test reads the whole coefficient (dw1:dw0), not just its low
// word: 2^64 = 1 (mod 5), so the high word changes the answer.
static void test_round05UpWideCoefficient(void) {
    const struct {
        int64_t dw0;
        int64_t dw1;
        bool multipleOf5;
    } cases[] = {
        {(int64_t)UINT64_C(0x0), (int64_t)UINT64_C(0x1), false}, // 2^64
        {(int64_t)UINT64_C(0x4), (int64_t)UINT64_C(0x1), true}, // 2^64 + 4
        {(int64_t)UINT64_C(0xFFFFFFFFFFFFFFFF), (int64_t)UINT64_C(0x0), true}, // 2^64 - 1
        {(int64_t)UINT64_C(0x5), (int64_t)UINT64_C(0x3), false}, // 3*2^64 + 5
        {(int64_t)UINT64_C(0x2), (int64_t)UINT64_C(0x3), true}, // 3*2^64 + 2
        {(int64_t)UINT64_C(0x35C9ADC5DEA00000), (int64_t)UINT64_C(0x36), true}, // 10^21
        {(int64_t)UINT64_C(0x35C9ADC5DEA00001), (int64_t)UINT64_C(0x36), false}, // 10^21 + 1
        {(int64_t)UINT64_C(0x378D8E63FFFFFFFB), (int64_t)UINT64_C(0x1ED09BEAD87C0), true}, // 10^34 - 5
        {(int64_t)UINT64_C(0x378D8E63FFFFFFFF), (int64_t)UINT64_C(0x1ED09BEAD87C0), false}, // 10^34 - 1
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        U128 c = fromLoHi_128_64x64(cases[i].dw0, cases[i].dw1);
        D128 t = d128_fromSignQExpCoeff(false, 0, c);
        D128 r = round05Up_fromTowardZero(t, true);
        U128 e = (cases[i].multipleOf5) ? add_128_128x128(c.dw0, c.dw1, 1, 0) : c;
        CHECK(d128_bitwiseEQ(r, d128_fromSignQExpCoeff(false, 0, e)), "case %zu", i);
    }
}

// Non-finite results pass through, even when inexact.
static void test_round05UpNonFinite(void) {
    CHECK(d128_bitwiseEQ(round05Up_fromTowardZero(D128_POS_INFINITY, true), D128_POS_INFINITY), "inf");
    CHECK(d128_bitwiseEQ(round05Up_fromTowardZero(D128_QNAN0, true), D128_QNAN0), "nan");
}

int main(void) {
    test_round05UpLastDigit();
    test_round05UpWideCoefficient();
    test_round05UpNonFinite();
    return finish("test_round05_up");
}

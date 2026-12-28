// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// The D128 layout accessors and layout names (D128.h): rawLo64/rawHi64, coeffLo64,
// coeffHiBits, qExpFinite, hi64QExp, the sae family (isSpecialTerm, isSpecial,
// saeExpOnly, saeFlipSign, qExpWindowOffset), canonicalized, D128_INIT_FINITE and
// the D128_HI64_ constants. Every check is stated against the value, not the bits,
// so it holds for any layout behind the accessors.

#include "core_test.h"
#include "D128NonComputational.h"

static const char *const VALUES[] = {
    "0", "-0", "0E-6176", "-0E+6111", "1", "-1", "-1.5", "7E+6111", "-7E-6176",
    "12345678901234567890", "-123456789012345678901234567890", "9999999999999999999999999999999999E+6111",
    "1E+1023", "1E-3072", "1E+1024", "-1E-3073", "5E-6176", "18446744073709551615", "18446744073709551616",
    "Infinity", "-Infinity", "NaN", "-NaN123", "sNaN", "-sNaN999999999999999999999999999999999",
};
#define N_VALUES (sizeof VALUES / sizeof VALUES[0])

static void test_rawWordsRoundTrip(void) {
    for (size_t i = 0; i < N_VALUES; i++) {
        D128 x = dec(VALUES[i]);
        D128 y = d128_make(d128_rawLo64(x), d128_rawHi64(x));
        CHECK(d128_bitwiseEQ(x, y), "%s: make(rawLo64, rawHi64) differs", VALUES[i]);
        CHECK(d128_bitwiseEQ(d128_canonicalized(x), x), "%s: canonicalized changed a canonical value", VALUES[i]);
    }
}

static void test_coefficientAndExponent(void) {
    int32_t oneQExp = 0;
    D128 one = dec("1");
    int64_t oneSae = d128_qExpAndSignBit(one);
    for (size_t i = 0; i < N_VALUES; i++) {
        D128 x = dec(VALUES[i]);
        CHECK(d128_isSpecial(x) == d128_isNotFinite(x), "%s: isSpecial", VALUES[i]);
        int64_t sae = d128_qExpAndSignBit(x);
        CHECK((d128_isSpecialTerm(sae) != 0) == d128_isNotFinite(x), "%s: isSpecialTerm", VALUES[i]);
        CHECK(d128_saeFlipSign(sae, false) == sae, "%s: saeFlipSign(false)", VALUES[i]);
        CHECK(d128_saeFlipSign(sae, true) == d128_qExpAndSignBit(d128_negate(x)), "%s: saeFlipSign(true)", VALUES[i]);
        CHECK(((d128_rawHi64(x) & D128_HI64_SIGN) != 0) == d128_signFlag(x), "%s: D128_HI64_SIGN", VALUES[i]);
        CHECK(d128_rawHi64(d128_negate(x)) == (d128_rawHi64(x) ^ D128_HI64_SIGN), "%s: sign bit position", VALUES[i]);
        uint64_t window = (uint64_t)d128_qExpWindowOffset(sae);
        if (!d128_isFinite(x)) {
            CHECK(window > 4095, "%s: a special is outside the exponent window", VALUES[i]);
            continue;
        }
        int32_t q = d128_qExp(x);
        U128 c = d128_u128(x);
        CHECK(d128_qExpFinite(x) == q, "%s: qExpFinite", VALUES[i]);
        CHECK(d128_hi64QExp(d128_rawHi64(x)) == q, "%s: hi64QExp", VALUES[i]);
        CHECK(d128_coeffLo64(x) == c.dw0, "%s: coeffLo64", VALUES[i]);
        CHECK((d128_rawHi64(x) & D128_HI64_COEFF_MASK) == c.dw1, "%s: D128_HI64_COEFF_MASK", VALUES[i]);
        CHECK(ushr_64_64(d128_coeffHiBits(x), 64 - D128_HI64_COEFF_BITS) == c.dw1, "%s: coeffHiBits", VALUES[i]);
        CHECK(d128_saeExpOnly(sae) - d128_saeExpOnly(oneSae) == q - oneQExp, "%s: saeExpOnly gap", VALUES[i]);
        CHECK(d128_saeExpOnly(sae ^ d128_qExpAndSignBit(d128_negate(x))) == 0, "%s: saeExpOnly of a sign-only XOR",
              VALUES[i]);
        bool inWindow = (q >= -3072) && (q <= 1023);
        CHECK((window <= 4095) == inWindow, "%s: qExpWindowOffset", VALUES[i]);
    }
}

static const D128 INIT_ONE = D128_INIT_FINITE(0, 0, 1);
static const D128 INIT_HALF_CENT_NEG = D128_INIT_FINITE(1, -3, 5);
static const D128 INIT_TOP = D128_INIT_FINITE(0, 6111, 7);
static const D128 INIT_NEG_ZERO_BOTTOM = D128_INIT_FINITE(1, -6176, 0);
static const D128 INIT_WORD = D128_INIT_FINITE(0, 2, INT64_C(9223372036854775807));

static void test_initFinite(void) {
    CHECK(d128_bitwiseEQ(INIT_ONE, dec("1")), "D128_INIT_FINITE(0, 0, 1)");
    CHECK(d128_bitwiseEQ(INIT_HALF_CENT_NEG, dec("-0.005")), "D128_INIT_FINITE(1, -3, 5)");
    CHECK(d128_bitwiseEQ(INIT_TOP, dec("7E+6111")), "D128_INIT_FINITE(0, 6111, 7)");
    CHECK(d128_bitwiseEQ(INIT_NEG_ZERO_BOTTOM, dec("-0E-6176")), "D128_INIT_FINITE(1, -6176, 0)");
    CHECK(d128_bitwiseEQ(INIT_WORD, dec("9223372036854775807E+2")), "D128_INIT_FINITE(0, 2, 2^63 - 1)");
}

int main(void) {
    test_rawWordsRoundTrip();
    test_coefficientAndExponent();
    test_initFinite();
    return finish("test_d128_accessors");
}

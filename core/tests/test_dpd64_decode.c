// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Decode tests for the decimal64 (DPD) decoder d128_from_dpd64.
//
// decimal64 is a strict subset of decimal128, so decoding a 64-bit word is exact:
// the resulting D128 must be bitwise-equal to the same value built from the Core
// factories. There is no decimal64 encoder (decode-only scope), so each case pairs
// a hand-derived 64-bit pattern with its expected D128 rather than round-tripping.

#include "core_test.h"
#include "D128CodecDpd.h"

static void test_decodeAllCases(void) {
    const struct {
        const char *name;
        uint64_t bits;
        D128 expected;
    } cases[] = {
        {"one", 0x2238000000000001ULL, decimalFNZ_64x64(false, 0, 1, 0)},
        {"negOne", 0xA238000000000001ULL, decimalFNZ_64x64(true, 0, 1, 0)},
        {"seven", 0x2238000000000007ULL, decimalFNZ_64x64(false, 0, 7, 0)},
        {"thousand", 0x2238000000000400ULL, decimalFNZ_64x64(false, 0, 1000, 0)},
        {"oneDotZeroZero", 0x2230000000000080ULL, decimalFNZ_64x64(false, -2, 100, 0)},
        {"tenToThe15_leadingDigit", 0x2638000000000000ULL, decimalFNZ_64x64(false, 0, 1000000000000000, 0)},
        {"caseB_nineLeading", 0x6E38000000000000ULL, decimalFNZ_64x64(false, 0, 9000000000000000, 0)},
        {"posZero_q0", 0x2238000000000000ULL, d128_zero(false, 0)},
        {"negZero_q0", 0xA238000000000000ULL, d128_zero(true, 0)},
        {"posInfinity", 0x7800000000000000ULL, d128_infinity(false)},
        {"negInfinity", 0xF800000000000000ULL, d128_infinity(true)},
        {"posQNaN", 0x7C00000000000000ULL, d128_nan_64x64(false, false, 0, 0)},
        {"posSNaN", 0x7E00000000000000ULL, d128_nan_64x64(false, true, 0, 0)},
        {"negQNaN", 0xFC00000000000000ULL, d128_nan_64x64(true, false, 0, 0)},
        {"qnan_payload_5", 0x7C00000000000005ULL, d128_nan_64x64(false, false, 5, 0)},
        {"qnan_payload_1000", 0x7C00000000000400ULL, d128_nan_64x64(false, false, 1000, 0)},
        {"snan_payload_5", 0x7E00000000000005ULL, d128_nan_64x64(false, true, 5, 0)},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        D128 decoded = d128_from_dpd64((int64_t)cases[i].bits);
        D128 e = cases[i].expected;
        CHECK(d128_bitwiseEQ(decoded, e), "dpd64 decode mismatch for %s", cases[i].name);
        CHECK(d128_isNaN(decoded) == d128_isNaN(e) && d128_isSignaling(decoded) == d128_isSignaling(e) &&
                  d128_isInfinite(decoded) == d128_isInfinite(e) && d128_isZero(decoded) == d128_isZero(e) &&
                  d128_signFlag(decoded) == d128_signFlag(e),
              "classification mismatch for %s", cases[i].name);
        if (d128_isFiniteNonzero(e)) { CHECK(d128_qExp(decoded) == d128_qExp(e), "qExp %s", cases[i].name); }
        if (d128_isNaN(e)) {
            U128 a = d128_nanPayload(decoded), b = d128_nanPayload(e);
            CHECK(a.dw0 == b.dw0 && a.dw1 == b.dw1, "payload %s", cases[i].name);
        }
    }
}

// dpd64ParseDecTestHex: the dectest `#` + 16-hex-digit decimal64 spelling.
static bool dpd64ParseDecTestHex(const char *s, uint64_t *out) {
    if (strlen(s) != 17 || s[0] != '#') { return false; }
    uint64_t v = 0;
    for (int i = 1; i < 17; i++) {
        char c = s[i];
        int nib;
        if (c >= '0' && c <= '9') { nib = c - '0'; } else if (c >= 'A' && c <= 'F') { nib = c - 'A' + 10; }
        else if (c >= 'a' && c <= 'f') { nib = c - 'a' + 10; } else { return false; }
        v = (v << 4) | (uint64_t)nib;
    }
    *out = v;
    return true;
}

// Parser round-trip: the `#` + 16-hex-digit dectest spelling must yield the
// same bits, and malformed input must be rejected.
static void test_hexParser(void) {
    uint64_t v = 0;
    CHECK(dpd64ParseDecTestHex("#2238000000000001", &v) && v == 0x2238000000000001ULL, "#2238000000000001");
    CHECK(dpd64ParseDecTestHex("#7c00000000000005", &v) && v == 0x7C00000000000005ULL, "#7c00000000000005");
    CHECK(!dpd64ParseDecTestHex("2238000000000001", &v), "missing '#'");
    CHECK(!dpd64ParseDecTestHex("#22380000000000", &v), "too short");
    CHECK(!dpd64ParseDecTestHex("#2238000000000001A", &v), "too long");
    CHECK(!dpd64ParseDecTestHex("#22380000000000GG", &v), "non-hex");
}

int main(void) {
    test_decodeAllCases();
    test_hexParser();
    return finish("test_dpd64_decode");
}

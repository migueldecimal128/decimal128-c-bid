// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Decode tests for the decimal64 (BID) decoder d128_from_bid64.
//
// decimal64 is a strict subset of decimal128, so decoding a 64-bit word is exact:
// the resulting D128 must be bitwise-equal to the same value built from the Core
// factories. There is no decimal64 encoder (decode-only scope), so each case pairs
// a hand-derived 64-bit pattern with its expected D128 rather than round-tripping.

#include "core_test.h"
#include "D128CodecBid.h"

static void test_decodeAllCases(void) {
    const struct {
        const char *name;
        uint64_t bits;
        D128 expected;
    } cases[] = {
        {"one", 0x31C0000000000001ULL, decimalFNZ_64x64(false, 0, 1, 0)},
        {"negOne", 0xB1C0000000000001ULL, decimalFNZ_64x64(true, 0, 1, 0)},
        {"hundred_q0", 0x31C0000000000064ULL, decimalFNZ_64x64(false, 0, 100, 0)},
        {"oneDotZeroZero", 0x3180000000000064ULL, decimalFNZ_64x64(false, -2, 100, 0)},
        {"seven", 0x31C0000000000007ULL, decimalFNZ_64x64(false, 0, 7, 0)},
        {"caseB_prefix8", ((6940ULL << 50)) | 5, decimalFNZ_64x64(false, 0, ((int64_t)8 << 50) | 5, 0)},
        {"caseB_prefix9_noncanonical", ((6941ULL << 50)) | 0, d128_zero(false, 0)},
        {"posZero_q0", 0x31C0000000000000ULL, d128_zero(false, 0)},
        {"posInfinity", 0x7800000000000000ULL, d128_infinity(false)},
        {"negInfinity", 0xF800000000000000ULL, d128_infinity(true)},
        {"posQNaN", 0x7C00000000000000ULL, d128_nan_64x64(false, false, 0, 0)},
        {"posSNaN", 0x7E00000000000000ULL, d128_nan_64x64(false, true, 0, 0)},
        {"negQNaN", 0xFC00000000000000ULL, d128_nan_64x64(true, false, 0, 0)},
        {"qnan_payload_12345", 0x7C00000000003039ULL, d128_nan_64x64(false, false, 12345, 0)},
        {"snan_payload_12345", 0x7E00000000003039ULL, d128_nan_64x64(false, true, 12345, 0)},
        {"qnan_payload_max15", 0x7C00000000000000ULL | 999999999999999ULL, d128_nan_64x64(false, false, 999999999999999, 0)},
        {"qnan_payload_noncanonical", 0x7C00000000000000ULL | 1000000000000000ULL, d128_nan_64x64(false, false, 0, 0)},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        D128 decoded = d128_from_bid64((int64_t)cases[i].bits);
        D128 e = cases[i].expected;
        CHECK(d128_bitwiseEQ(decoded, e), "bid64 decode mismatch for %s", cases[i].name);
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

int main(void) {
    test_decodeAllCases();
    return finish("test_bid64_decode");
}

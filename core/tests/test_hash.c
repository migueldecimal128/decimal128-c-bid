// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Exercises d128_hash64 and the canonical hash key it is built on: values equal
// under d128_isEqual hash equal (cohort members, both zeros), every NaN hashes
// alike, d128_hash64 is a fixed function of the value, and the stripped key
// matches an independent reference across one- and two-word coefficients.

#include "wrapper_test.h"

static void test_hashEqualValuesHashEqual(void) {
    static const char *const groups[][7] = {
        {"1", "1.0", "1.00", "100E-2", "0.1E1", "1000000000000000000000000000000000E-33", NULL},
        {"-1", "-1.000", "-10E-1", NULL},
        {"0", "-0", "0E+10", "-0.000", "0E-6176", "-0E+6111", NULL},
        {"Inf", "+Infinity", NULL},
        {"-Inf", NULL},
        {"NaN", "-NaN", "sNaN", "NaN123", "-sNaN7", NULL},
        {"123456789012345678901234567890000", "12345678901234567890123456789E4", "1.2345678901234567890123456789E32", NULL},
        {"10000000000000000000", "1E19", "1.0000000000000000000E19", NULL},
        {"18446744073709551615", NULL},
        {"18446744073709551620", "1844674407370955162E1", NULL},
        {"9999999999999999999999999999999999", NULL},
        {"9999999999999999999999999999999990", "999999999999999999999999999999999E1", NULL},
        {"5E6144", "50E6143", "5000000000000000000000000000000000E6111", NULL},
        {"1E-6176", NULL},
    };
    enum { GROUPS = (int)(sizeof(groups) / sizeof(groups[0])) };
    HashKey keys[GROUPS];
    for (int g = 0; g < GROUPS; g++) {
        D128 first = dec(groups[g][0]);
        HashKey k0 = d128_hashKey(first);
        uint64_t h0 = d128_hash64(first);
        for (int i = 1; groups[g][i] != NULL; i++) {
            D128 d = dec(groups[g][i]);
            if (!d128_isNaN(first)) {
                CHECK(d128_isEqual(first, d), "test premise: %s != %s", groups[g][0], groups[g][i]);
            }
            CHECK(hashKey_equal(d128_hashKey(d), k0), "key %s != key %s", groups[g][i], groups[g][0]);
            CHECK(d128_hash64(d) == h0, "hash %s != hash %s", groups[g][i], groups[g][0]);
        }
        for (int e = 0; e < g; e++) {
            CHECK(!hashKey_equal(keys[e], k0), "group %s shares a key with group %s", groups[g][0], groups[e][0]);
        }
        keys[g] = k0;
    }
}

// splitmix64: a deterministic generator, so a failure reproduces.
static uint64_t rngState = UINT64_C(20261128);
static uint64_t rngNext(void) {
    uint64_t z = (rngState += UINT64_C(0x9E3779B97F4A7C15));
    z = (z ^ (z >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94D049BB133111EB);
    return z ^ (z >> 31);
}
static int rngIntn(int n) { return (int)(rngNext() % (uint64_t)n); }

// The reference coefficient of the digit string `m`: m * 10^0 parsed as an
// integer, which has no trailing zeros to strip.
static void referenceCoeff(const char *m, int64_t *dw0, int64_t *dw1) {
    U128 u = d128_u128(dec(m));
    *dw0 = u.dw0;
    *dw1 = u.dw1;
}

static void test_hashKeyMatchesReference(void) {
    char m[40], text[96], other[96];
    for (int i = 0; i < 200000; i++) {
        int n = 1 + rngIntn(34);
        int zeros = rngIntn(35 - n);
        m[0] = (char)('1' + rngIntn(9));
        for (int j = 1; j < n; j++) {
            m[j] = (j == n - 1) ? (char)('1' + rngIntn(9)) : (char)('0' + rngIntn(10));
        }
        m[n] = '\0';
        int exp = rngIntn(12000) - 6000;
        bool neg = rngIntn(2) == 1;
        snprintf(text, sizeof text, "%s%s%.*sE%d", neg ? "-" : "", m, zeros, "0000000000000000000000000000000000", exp);
        HashKey k = d128_hashKey(dec(text));
        int64_t wantDw0, wantDw1;
        referenceCoeff(m, &wantDw0, &wantDw1);
        int32_t wantTag = neg ? HASHKEY_NEG : HASHKEY_POS;
        if (!((k.coeffDw0 == wantDw0) && (k.coeffDw1 == wantDw1) && (k.exp == exp + zeros) && (k.tag == wantTag))) {
            CHECK(false, "%s: key {%lld %lld %d %d}, want coeff %s exp %d", text, (long long)k.coeffDw0,
                  (long long)k.coeffDw1, k.exp, k.tag, m, exp + zeros);
            return;
        }
        // A different member of the same cohort has the same key.
        if (n + zeros < 34) {
            int shift = 1 + rngIntn(34 - n - zeros);
            snprintf(other, sizeof other, "%s%s%.*sE%d", neg ? "-" : "", m, zeros + shift,
                     "0000000000000000000000000000000000", exp - shift);
            if (!hashKey_equal(d128_hashKey(dec(other)), k)) {
                CHECK(false, "%s: cohort member %s has a different key", text, other);
                return;
            }
        }
    }
}

static void test_hashDistinguishesSignAndExponent(void) {
    static const char *const pairs[][2] = {{"1", "-1"}, {"1", "10"}, {"Inf", "-Inf"}, {"Inf", "NaN"}, {"0", "NaN"}, {"1E-6176", "0"}};
    for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
        CHECK(d128_hash64(dec(pairs[i][0])) != d128_hash64(dec(pairs[i][1])), "%s and %s hash alike", pairs[i][0],
              pairs[i][1]);
        CHECK(!hashKey_equal(d128_hashKey(dec(pairs[i][0])), d128_hashKey(dec(pairs[i][1]))), "%s and %s have one key",
              pairs[i][0], pairs[i][1]);
    }
}

// d128_hash64 is unseeded: a fixed function of the value, the same in every
// process and build. These pinned values catch a change to the mixing.
static void test_hash64IsFixed(void) {
    static const struct {
        const char *text;
        uint64_t hash;
    } pins[] = {
        {"1", UINT64_C(0x5AB63AD545355D6A)},
        {"-1", UINT64_C(0x65C14DD919AD0E1F)},
        {"0", UINT64_C(0x0000000000000000)},
        {"Inf", UINT64_C(0x3ABF2A20650683E7)},
        {"NaN", UINT64_C(0x47900468A8F01875)},
        {"9999999999999999999999999999999999E-6176", UINT64_C(0x6207159FCDB51949)},
    };
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); i++) {
        uint64_t h = d128_hash64(dec(pins[i].text));
        CHECK(h == pins[i].hash, "%s: hash 0x%016llX, want 0x%016llX", pins[i].text, (unsigned long long)h,
              (unsigned long long)pins[i].hash);
    }
}

// d128_hash64 agrees with d128_isEqual: cohort members, both zeros and every NaN
// hash alike; a few values that differ hash apart.
static void test_hash64AgreesWithEquality(void) {
    static const char *const groups[][5] = {
        {"1", "1.00", "100E-2", NULL},
        {"0", "-0", "0E+10", NULL},
        {"NaN", "-NaN", "sNaN", "NaN123", NULL},
        {"5E6144", "50E6143", "5000000000000000000000000000000000E6111", NULL},
    };
    for (size_t g = 0; g < sizeof(groups) / sizeof(groups[0]); g++) {
        uint64_t h0 = d128_hash64(dec(groups[g][0]));
        for (int i = 1; groups[g][i] != NULL; i++) {
            CHECK(d128_hash64(dec(groups[g][i])) == h0, "hash64(%s) != hash64(%s)", groups[g][i], groups[g][0]);
        }
    }
    static const char *const pairs[][2] = {
        {"1", "-1"},
        {"1", "10"},
        {"Inf", "-Inf"},
        {"0", "1E-6176"},
    };
    for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
        CHECK(d128_hash64(dec(pairs[i][0])) != d128_hash64(dec(pairs[i][1])), "%s and %s hash alike", pairs[i][0],
              pairs[i][1]);
    }
}

int main(void) {
    test_hashEqualValuesHashEqual();
    test_hashKeyMatchesReference();
    test_hashDistinguishesSignAndExponent();
    test_hash64IsFixed();
    test_hash64AgreesWithEquality();
    return finish("test_hash");
}

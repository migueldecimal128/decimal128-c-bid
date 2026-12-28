// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// bitLen / digitLen for 128 and 256 bits: fixed cases, the power-of-ten
// boundary sweeps, random sweeps, and a GMP cross-check.

#include <string.h>

#include "test_util.h"
#include "CalcBitLenDigitLen.h"
#include "U256AddSub.h"
#include "U256Mul.h"

static int failures = 0;

static int digitLenOf(mpz_t v) {
    if (mpz_sgn(v) == 0) { return 0; }
    char buf[128];
    mpz_get_str(buf, 10, v);
    return (int)strlen(buf);
}

static void test_testCases(void) {
    const struct {
        const char *a;
        int expected;
    } tcs[] = {
        {"1", 1},
        {"99999999999999999999999999999999999999", 38},
        {"100000000000000000000000000000000000000", 39},
        {"100000000000000000000000000000000000001", 39},
    };
    mpz_t v;
    mpz_init(v);
    for (int i = 0; i < 4; i++) {
        mpz_set_str(v, tcs[i].a, 10);
        int64_t l[2];
        mpz_get_limbs(v, l, 2);
        CHECK(digitLen_int_128(l[0], l[1]) == tcs[i].expected, "calcDigitLen(%s)", tcs[i].a);
    }
    mpz_clear(v);
}

// Boundary sweep ported from decimal128-kotlin TestCalcDigitCount64: every
// power of 10 is tested at 10^k - 1, 10^k, and 10^k + 1, since the
// bitLen-based estimate is only ever off at a power-of-10 boundary.

static void test_boundarySweep128(void) {
    CHECK(digitLen_int_128(0, 0) == 0, "0");
    CHECK(digitLen_int_128(-1, -1) == 39, "max");
    mpz_t p, v;
    mpz_inits(p, v, NULL);
    for (int k = 0; k <= 38; k++) {
        mpz_ten(p, k);
        for (int d = -1; d <= 1; d++) {
            if (d < 0) { mpz_sub_ui(v, p, 1); } else { mpz_add_ui(v, p, (unsigned long)d); }
            int64_t l[2];
            mpz_get_limbs(v, l, 2);
            CHECK(digitLen_int_128(l[0], l[1]) == (d < 0 ? k : k + 1), "10^%d %+d", k, d);
        }
    }
    mpz_clears(p, v, NULL);
}

static void test_boundarySweep256(void) {
    CHECK(digitLen_int_256(0, 0, 0, 0) == 0, "0");
    CHECK(digitLen_int_256(-1, -1, -1, -1) == 78, "max");
    // bitLen 129: (129 * 1233) >> 12 == 38, exercises the max(_, 39) clamp
    CHECK(digitLen_int_256(0, 0, 1, 0) == 39, "bitLen 129 clamp");
    U256 p = {1, 0, 0, 0}; // 10^k
    for (int k = 0; k <= 77; k++) {
        // for k == 0, 10^0 - 1 == 0, which has digitLen 0 == k
        U256 pm1 = sub_256_256x256(p.dw0, p.dw1, p.dw2, p.dw3, 1, 0, 0, 0);
        U256 pp1 = add_256_256x64(p.dw0, p.dw1, p.dw2, p.dw3, 1);
        CHECK(digitLen_int_256(pm1.dw0, pm1.dw1, pm1.dw2, pm1.dw3) == k, "10^%d - 1", k);
        CHECK(digitLen_int_256(p.dw0, p.dw1, p.dw2, p.dw3) == k + 1, "10^%d", k);
        CHECK(digitLen_int_256(pp1.dw0, pp1.dw1, pp1.dw2, pp1.dw3) == k + 1, "10^%d + 1", k);
        if (k < 77) { p = mul_256_256x64(p.dw0, p.dw1, p.dw2, p.dw3, 10); }
    }
}

static void test_randomized128(void) {
    SplitMix64 rng = {0x0128D1617E11ULL};
    mpz_t v;
    mpz_init(v);
    for (int i = 0; i < 10000; i++) {
        int bitLen = splitmix_range(&rng, 1, 128);
        int64_t lo = (int64_t)splitmix_next(&rng), hi = (int64_t)splitmix_next(&rng);
        mpz_set_u128v(v, lo, hi);
        mpz_fdiv_q_2exp(v, v, (unsigned long)(128 - bitLen));
        int64_t l[2];
        mpz_get_limbs(v, l, 2);
        CHECK(digitLen_int_128(l[0], l[1]) == digitLenOf(v), "random 128 #%d", i);
    }
    mpz_clear(v);
}

static void test_randomized256(void) {
    SplitMix64 rng = {0x0256D1617E11ULL};
    mpz_t v;
    mpz_init(v);
    for (int i = 0; i < 2000; i++) {
        int digitLen = splitmix_range(&rng, 1, 77);
        mpz_set_ui(v, (unsigned long)splitmix_range(&rng, 1, 9));
        for (int j = 1; j < digitLen; j++) {
            mpz_mul_ui(v, v, 10);
            mpz_add_ui(v, v, (unsigned long)splitmix_range(&rng, 0, 9));
        }
        int64_t l[4];
        mpz_get_limbs(v, l, 4);
        CHECK(digitLen_int_256(l[0], l[1], l[2], l[3]) == digitLen, "random 256 #%d", i);
    }
    mpz_clear(v);
}

static void test_bitLen_and_digitLen_128(void) {
    const int64_t limbs[] = {0, 1, -1, INT64_MIN, 0x0123456789ABCDEF};
    mpz_t v;
    mpz_init(v);
    for (int i = 0; i < 5; i++) {
        for (int j = 0; j < 5; j++) {
            mpz_set_u128v(v, limbs[j], limbs[i]);
            int bits = mpz_sgn(v) == 0 ? 0 : (int)mpz_sizeinbase(v, 2);
            CHECK(bitLen_int_128(limbs[j], limbs[i]) == bits, "bitLen %d %d", i, j);
            CHECK(digitLen_int_128(limbs[j], limbs[i]) == digitLenOf(v), "digitLen %d %d", i, j);
        }
    }
    mpz_clear(v);
}

static void test_bitLen_and_digitLen_256(void) {
    const int64_t m = -1;
    const int64_t vals[][4] = {
        {0, 0, 0, 0}, {1, 0, 0, 0}, {m, m, 0, 0}, {m, m, m, 0}, {m, m, m, m},
        {0x0123456789ABCDEF, 0xCAFE, 0xBEEF, 0x42}, {0, 0, 1, 0}, {0, 0, 0, 1},
    };
    mpz_t v;
    mpz_init(v);
    for (int i = 0; i < 8; i++) {
        const int64_t *x = vals[i];
        mpz_set_u256v(v, x[0], x[1], x[2], x[3]);
        int bits = mpz_sgn(v) == 0 ? 0 : (int)mpz_sizeinbase(v, 2);
        CHECK(bitLen_int_256(x[0], x[1], x[2], x[3]) == bits, "bitLen %d", i);
        CHECK(digitLen_int_256(x[0], x[1], x[2], x[3]) == digitLenOf(v), "digitLen %d", i);
    }
    mpz_clear(v);
}

int main(void) {
    test_testCases();
    test_boundarySweep128();
    test_boundarySweep256();
    test_randomized128();
    test_randomized256();
    test_bitLen_and_digitLen_128();
    test_bitLen_and_digitLen_256();
    if (failures != 0) {
        fprintf(stderr, "test_calc_bit_len_digit_len: %d failures\n", failures);
        return 1;
    }
    printf("test_calc_bit_len_digit_len: OK\n");
    return 0;
}

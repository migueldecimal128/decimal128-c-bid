// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Barrett divide by 10^pow10 (pow10 1..13): the 256/64 entry over a table and
// a random round-trip sweep, the 64-bit Barrett step, and the 128-bit divide.

#include <string.h>

#include "test_util.h"
#include "BarrettStep.h"
#include "DivPow10Barrett.h"
#include "PrimitiveTables.h"
#include "U256AddSub.h"
#include "U256Mul.h"

static int failures = 0;

static U256 u256FromDecimal(const char *s) {
    char clean[128];
    size_t n = 0;
    for (const char *p = s; *p != '\0'; p++) {
        if (*p != '_') { clean[n++] = *p; }
    }
    clean[n] = '\0';
    mpz_t v;
    mpz_init(v);
    mpz_set_str(v, clean, 10);
    int64_t l[4];
    mpz_get_limbs(v, l, 4);
    mpz_clear(v);
    return (U256){l[0], l[1], l[2], l[3]};
}

// q * 10^pow10 + r == x
static bool roundTrips(U256 x, Quot256Rem64 qr, int pow10) {
    U256 prod = mul_256_256x64(qr.quotDw0, qr.quotDw1, qr.quotDw2, qr.quotDw3, pow10_128_dw0(pow10));
    U256 back = add_256_256x64(prod.dw0, prod.dw1, prod.dw2, prod.dw3, qr.remDw0);
    return back.dw0 == x.dw0 && back.dw1 == x.dw1 && back.dw2 == x.dw2 && back.dw3 == x.dw3;
}

static void test_barrettDivPow10(void) {
    const struct {
        const char *name;
        const char *x; // decimal string for U256
        int pow10;
        const char *expectedQ; // decimal string for U256
        uint64_t expectedR;
    } cases[] = {
        {"pow10=1, x=0", "0", 1, "0", 0ULL},
        {"pow10=1, x=10 (exact)", "10", 1, "1", 0ULL},
        {"pow10=1, x=27", "27", 1, "2", 7ULL},
        {"pow10=1, x=9 (less than divisor)", "9", 1, "0", 9ULL},
        {"pow10=1, x=UInt64.max", "18446744073709551615", 1, "1844674407370955161", 5ULL},
        {"pow10=2, x=12345", "12345", 2, "123", 45ULL},
        {"pow10=3, x=1234567890", "1234567890", 3, "1234567", 890ULL},
        {"pow10=4, x=99999 (exact-1)", "99999", 4, "9", 9999ULL},
        {"pow10=4, x=2^128-1 (exercises 54_172 kernel)", "340282366920938463463374607431768211455", 4, "34028236692093846346337460743176821", 1455ULL},
        {"pow10=4, x=2^192-1 (exercises 54_226 kernel)", "6277101735386680763835789423207666416102355444464034512895", 4, "627710173538668076383578942320766641610235544446403451", 2895ULL},
        {"pow10=4, x=10^77-1 (max 77-digit value, exercises 54_256 kernel)", "99999999999999999999999999999999999999999999999999999999999999999999999999999", 4, "9999999999999999999999999999999999999999999999999999999999999999999999999", 9999ULL},
        {"pow10=5, x=10^10 (exact)", "10000000000", 5, "100000", 0ULL},
        {"pow10=6, x=10^12+1", "1000000000001", 6, "1000000", 1ULL},
        {"pow10=7, x=10^15-1", "999999999999999", 7, "99999999", 9999999ULL},
        {"pow10=10, x=10^20", "100000000000000000000", 10, "10000000000", 0ULL},
        {"pow10=13, x=10^26 (exact)", "100000000000000000000000000", 13, "10000000000000", 0ULL},
        {"pow10=10, x=2^128", "340282366920938463463374607431768211456", 10, "34028236692093846346337460743", 1768211456ULL},
        {"pow10=10, x=2^192-1 (exercises 32_192 kernel)", "6277101735386680763835789423207666416102355444464034512895", 10, "627710173538668076383578942320766641610235544446", 4034512895ULL},
        {"pow10=10, x=10^77-1 (max 77-digit value, exercises 54_256 kernel)", "9999999999_9999999999_9999999999_9999999999_9999999999_9999999999_9999999999_9999999", 10, "9999999999999999999999999999999999999999999999999999999999999999999", 9999999999ULL},
        {"pow10=13, x=10^77-1 (max 77-digit value, exercises 54_256 kernel)", "9999999999_9999999999_9999999999_9999999999_9999999999_9999999999_9999999999_9999999", 13, "9999999999999999999999999999999999999999999999999999999999999999", 9999999999999ULL},
        {"pow10=5, x=2^64 (just over 64-bit boundary)", "18446744073709551616", 5, "184467440737095", 51616ULL},
        {"pow10=5, x=2^128 (just over 128-bit boundary)", "340282366920938463463374607431768211456", 5, "3402823669209384634633746074317682", 11456ULL},
        {"pow10=5, x=2^192 (just over 192-bit boundary)", "6277101735386680763835789423207666416102355444464034512896", 5, "62771017353866807638357894232076664161023554444640345", 12896ULL},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        U256 x = u256FromDecimal(cases[i].x);
        U256 q = u256FromDecimal(cases[i].expectedQ);
        Quot256Rem64 qr = divPow10_q256r64_256_barrett(x.dw0, x.dw1, x.dw2, x.dw3, cases[i].pow10);
        CHECK(qr.quotDw0 == q.dw0 && qr.quotDw1 == q.dw1 && qr.quotDw2 == q.dw2 && qr.quotDw3 == q.dw3,
              "quotient mismatch for %s", cases[i].name);
        CHECK((uint64_t)qr.remDw0 == cases[i].expectedR, "remainder mismatch for %s", cases[i].name);
        CHECK(roundTrips(x, qr, cases[i].pow10), "round-trip failed for %s", cases[i].name);
    }
}

static void test_barrettDivPow10_randomized(void) {
    SplitMix64 rng = {0x0BA22E77D1F00010ULL};
    for (int i = 0; i < 1000; i++) {
        U256 x = {(int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng), (int64_t)splitmix_next(&rng),
                  (int64_t)splitmix_next(&rng)};
        int pow10 = splitmix_range(&rng, 1, 13);
        Quot256Rem64 qr = divPow10_q256r64_256_barrett(x.dw0, x.dw1, x.dw2, x.dw3, pow10);
        CHECK((uint64_t)qr.remDw0 < (uint64_t)pow10_128_dw0(pow10), "remainder out of range");
        CHECK(roundTrips(x, qr, pow10), "random round-trip failed pow10=%d", pow10);
    }
}

// MARK: - 64-bit Barrett step and the 128-bit divide (GMP oracle)

static void test_barrettStep_matchesUnsignedDivRem(void) {
    const int64_t dw64[] = {0, 1, 9, 10, 99, -1, INT64_MIN, 0x0123456789ABCDEF, 1000000000000000000};
    for (int i = 1; i <= 13; i++) {
        int64_t denom = pow5_64(i);
        for (size_t j = 0; j < sizeof dw64 / sizeof dw64[0]; j++) {
            Quot64Rem64 r = divRem_q64r64_64x64x64_mu_barrettStep(dw64[j], denom, D128_BARRETT_POW5_MU[i]);
            CHECK((uint64_t)r.quotDw0 == (uint64_t)dw64[j] / (uint64_t)denom, "q %zu / 5^%d", j, i);
            CHECK((uint64_t)r.remDw0 == (uint64_t)dw64[j] % (uint64_t)denom, "r %zu %% 5^%d", j, i);
        }
    }
}

static void test_barrettPow10_exactQuotientAndRemainder(void) {
    const int64_t x128[][2] = {{0, 0}, {1, 0}, {9, 0}, {10, 0}, {-1, 0}, {-1, -1},
                               {0x0123456789ABCDEF, 0x00000000DEADBEEF}, {-1, 0x0000FFFFFFFFFFFF}};
    mpz_t bx, d, q, r;
    mpz_inits(bx, d, q, r, NULL);
    for (int i = 0; i < 8; i++) {
        mpz_set_u128v(bx, x128[i][0], x128[i][1]);
        for (int p = 1; p <= 13; p++) {
            mpz_ten(d, p);
            mpz_fdiv_qr(q, r, bx, d);
            Quot128Rem64 qr = divPow10_q128r64_128_barrett(x128[i][0], x128[i][1], p);
            CHECK(mpz_eq_u128v(q, qr.quotDw0, qr.quotDw1), "q %d / 10^%d", i, p);
            CHECK(mpz_eq_limbs(r, (int64_t[]){qr.remDw0}, 1), "r %d %% 10^%d", i, p);
        }
    }
    mpz_clears(bx, d, q, r, NULL);
}

int main(void) {
    test_barrettDivPow10();
    test_barrettDivPow10_randomized();
    test_barrettStep_matchesUnsignedDivRem();
    test_barrettPow10_exactQuotientAndRemainder();
    if (failures != 0) {
        fprintf(stderr, "test_barrett_div_rem_pow10: %d failures\n", failures);
        return 1;
    }
    printf("test_barrett_div_rem_pow10: OK\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// The shared power tables (PrimitiveLayer.md §4.5, D16/D53), checked through
// the dword read surface every port exposes (the storage layout is per port).

#include "test_util.h"
#include "PrimitiveTables.h"

static int failures = 0;

static void test_pow10_u128_entriesMatch(void) {
    // Region A: 10^0..10^38.
    mpz_t t;
    mpz_init(t);
    for (int p = 0; p <= 38; p++) {
        mpz_ten(t, p);
        CHECK(mpz_eq_u128v(t, pow10_128_dw0(p), pow10_128_dw1(p)), "10^%d", p);
    }
    mpz_clear(t);
}

static void test_pow10_256_entriesMatch(void) {
    // Region B: 10^39..10^77, indexed by i = p - 39.
    mpz_t t;
    mpz_init(t);
    for (int p = 39; p <= 77; p++) {
        int i = p - 39;
        mpz_ten(t, p);
        CHECK(mpz_eq_u256v(t, pow10_256_dw0(i), pow10_256_dw1(i), pow10_256_dw2(i), pow10_256_dw3(i)), "10^%d", p);
    }
    mpz_clear(t);
}

static void test_pow5_64_entriesMatch(void) {
    // 5^0..5^13.
    mpz_t t;
    mpz_init(t);
    for (int p = 0; p <= 13; p++) {
        mpz_ui_pow_ui(t, 5, (unsigned long)p);
        CHECK(mpz_eq_limbs(t, (int64_t[]){pow5_64(p)}, 1), "5^%d", p);
    }
    mpz_clear(t);
}

int main(void) {
    test_pow10_u128_entriesMatch();
    test_pow10_256_entriesMatch();
    test_pow5_64_entriesMatch();
    if (failures != 0) {
        fprintf(stderr, "test_primitive_tables: %d failures\n", failures);
        return 1;
    }
    printf("test_primitive_tables: OK\n");
    return 0;
}

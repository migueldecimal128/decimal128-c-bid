// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// div1e1_q128res_128_magic: x / 10 with the residue of the discarded digit.

#include "test_util.h"
#include "DivMagic.h"

static int failures = 0;

static void test_testCases(void) {
    const struct {
        const char *name;
        int64_t n0, n1;
        const char *q; // expected quotient, decimal
        Residue residue;
    } tcs[] = {
        // Move a case to the top to debug it easily
        {"zero", 0, 0, "0", RESIDUE_EXACT},
        {"small_exact", 100, 0, "10", RESIDUE_EXACT},
        {"small_ltHalf", 102, 0, "10", RESIDUE_LT_HALF},
        {"small_half", 105, 0, "10", RESIDUE_HALF},
        {"small_gtHalf", 107, 0, "10", RESIDUE_GT_HALF},
        {"uint64_boundary", -1, 0, "1844674407370955161", RESIDUE_HALF},
        {"uint128_max", -1, -1, "34028236692093846346337460743176821145", RESIDUE_HALF},
    };
    mpz_t q;
    mpz_init(q);
    for (size_t i = 0; i < sizeof tcs / sizeof tcs[0]; i++) {
        Quot128Residue r = div1e1_q128res_128_magic(tcs[i].n0, tcs[i].n1);
        mpz_set_str(q, tcs[i].q, 10);
        CHECK(mpz_eq_u128v(q, r.quotDw0, r.quotDw1), "quotient mismatch: %s", tcs[i].name);
        CHECK(r.residue == tcs[i].residue, "residue mismatch: %s", tcs[i].name);
    }
    mpz_clear(q);
}

int main(void) {
    test_testCases();
    if (failures != 0) {
        fprintf(stderr, "test_u128_div10: %d failures\n", failures);
        return 1;
    }
    printf("test_u128_div10: OK\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// The Möller–Granlund DIV3BY2 step (divRem_q64r128_192x128x64_v_mg) against
// GMP, with half the inputs drawn just below the divisor, where the quotient
// estimate reaches 2^64 - 1. The step once computed its remainder as
// (n1:n0) - (q+1)*d, and q + 1 wrapped to 0 there (wrong D128 quotients
// whenever a quotient limb was all ones).

#include "test_util.h"
#include "ReciprocalDivMG.h"

static int failures = 0;

static void div3by2Check(uint64_t n2, uint64_t n1, uint64_t n0, uint64_t d1, uint64_t d0) {
    int64_t v = vReciprocal_64_128_mg((int64_t)d1, (int64_t)d0);
    Quot64Rem128 s = divRem_q64r128_192x128x64_v_mg((int64_t)n2, (int64_t)n1, (int64_t)n0, (int64_t)d1, (int64_t)d0, v);
    mpz_t num, d, q, r;
    mpz_inits(num, d, q, r, NULL);
    mpz_set_u128v(num, (int64_t)n1, (int64_t)n2);
    mpz_mul_2exp(num, num, 64);
    mpz_add_ui(num, num, (unsigned long)n0);
    mpz_set_u128v(d, (int64_t)d0, (int64_t)d1);
    mpz_fdiv_qr(q, r, num, d);
    CHECK(mpz_eq_limbs(q, (int64_t[]){s.quotDw0}, 1), "q: n=%llu:%llu:%llu", (unsigned long long)n2, (unsigned long long)n1, (unsigned long long)n0);
    CHECK(mpz_eq_u128v(r, s.remDw0, s.remDw1), "r: n=%llu:%llu:%llu", (unsigned long long)n2, (unsigned long long)n1, (unsigned long long)n0);
    mpz_clears(num, d, q, r, NULL);
}

static void test_div3by2NearTheTopAndRandom(void) {
    SplitMix64 rng = {64};
    for (int i = 0; i < 200000; i++) {
        uint64_t d1 = splitmix_next(&rng) | (1ULL << 63);
        uint64_t d0 = splitmix_next(&rng);
        uint64_t n2, n1;
        if (i % 2 == 0) {
            // (n2:n1) = d - 1 - small: the estimate lands on 2^64 - 1.
            uint64_t a = splitmix_next(&rng);
            uint64_t small = a >> (splitmix_next(&rng) % 64);
            n1 = d0 - small;
            n2 = d1 - (d0 < small);
            uint64_t b = (n1 == 0);
            n1 -= 1;
            n2 -= b;
        } else {
            n2 = splitmix_next(&rng) % d1;
            n1 = splitmix_next(&rng);
        }
        div3by2Check(n2, n1, splitmix_next(&rng), d1, d0);
    }
    // The extreme: (n2:n1) = d - 1 and n0 = 2^64 - 1, quotient 2^64 - 1.
    div3by2Check(UINT64_MAX, UINT64_MAX - 1, UINT64_MAX, UINT64_MAX, UINT64_MAX);
    div3by2Check((1ULL << 63) - 1, UINT64_MAX, UINT64_MAX, 1ULL << 63, 0); // (n2:n1) = d - 1
}

int main(void) {
    test_div3by2NearTheTopAndRandom();
    if (failures != 0) {
        fprintf(stderr, "test_reciprocal_div_mg: %d failures\n", failures);
        return 1;
    }
    printf("test_reciprocal_div_mg: OK\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Tier-0 conformance (PrimitiveLayer.md Section 3.2). The cases deliberately
// exercise the sign boundary, where the unsigned contract diverges from a
// signed int64, since that divergence is the whole reason these ops are named.

#include "test_util.h"
#include "Tier0.h"

static int failures = 0;

#define MAX_U ((int64_t)-1)   // 2^64 - 1, "-1" signed
#define BIT63 INT64_MIN       // 2^63, "min" signed

static void test_umulHi_matchesBigInteger(void) {
    const int64_t xs[] = {0, 1, 2, 10, BIT63, MAX_U, 0x0123456789ABCDEF, (int64_t)0xDEADBEEFCAFEBABEULL};
    mpz_t a, b, p;
    mpz_inits(a, b, p, NULL);
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 8; j++) {
            mpz_set_u64v(a, xs[i]);
            mpz_set_u64v(b, xs[j]);
            mpz_mul(p, a, b);
            mpz_fdiv_q_2exp(p, p, 64);
            CHECK(mpz_eq_limbs(p, (int64_t[]){umulHi_64_64x64(xs[i], xs[j])}, 1), "umulHi(%d, %d)", i, j);
        }
    }
    mpz_clears(a, b, p, NULL);
}

static void test_udiv_urem_unsignedSemantics(void) {
    // MAX_U / 2: signed division of -1 would give 0; unsigned must give 2^63 - 1.
    CHECK(udiv_64_64x64(MAX_U, 2) == 0x7FFFFFFFFFFFFFFF, "MAX_U / 2");
    CHECK(urem_64_64x64(MAX_U, 2) == 1, "MAX_U %% 2");
    // BIT63 (2^63) / 3.
    CHECK((uint64_t)udiv_64_64x64(BIT63, 3) == (1ULL << 63) / 3, "2^63 / 3");
    CHECK((uint64_t)urem_64_64x64(BIT63, 3) == (1ULL << 63) % 3, "2^63 %% 3");
    CHECK(udiv_64_64x64(5, 7) == 0, "5 / 7");
    CHECK(urem_64_64x64(5, 7) == 5, "5 %% 7");
}

static void test_ucmp_isMinusOneZeroPlusOne_acrossSignBoundary(void) {
    // Signed: BIT63 < 1. Unsigned: BIT63 (2^63) > 1.
    CHECK(ucmp_int_64x64(BIT63, 1) == 1, "2^63 > 1");
    CHECK(ucmp_int_64x64(1, BIT63) == -1, "1 < 2^63");
    CHECK(ucmp_int_64x64(MAX_U, MAX_U) == 0, "max == max");
    CHECK(ucmp_int_64x64(MAX_U, 0) == 1, "max > 0");
    CHECK(ucmp_int_64x64(0, 1) == -1, "0 < 1");
}

static void test_clz_definedAtZeroAndBoundaries(void) {
    CHECK(clz_int_64(0) == 64, "clz 0");
    CHECK(clz_int_64(BIT63) == 0, "clz top bit");
    CHECK(clz_int_64(MAX_U) == 0, "clz max");
    CHECK(clz_int_64(1) == 63, "clz 1");
    CHECK(clz_int_64(0xFF) == 56, "clz 0xFF");
}

static void test_ushr_isLogicalNotArithmetic(void) {
    // Arithmetic >> on MAX_U (-1) stays -1; logical >>> must zero-fill.
    CHECK(ushr_64_64(MAX_U, 1) == 0x7FFFFFFFFFFFFFFF, "ushr 1");
    CHECK(ushr_64_64(MAX_U, 63) == 1, "ushr 63");
    CHECK(ushr_64_64(MAX_U, 0) == MAX_U, "ushr 0");
    CHECK(ushr_64_64(BIT63, 63) == 1, "ushr top bit");
}

static void test_hi32_lo32_splitDword(void) {
    int64_t v = (int64_t)0xDEADBEEFCAFEBABEULL;
    CHECK(hi32_64(v) == 0xDEADBEEF, "hi32");
    CHECK(lo32_64(v) == 0xCAFEBABE, "lo32");
    // Reassembly round-trips.
    CHECK(((hi32_64(v) << 32) | lo32_64(v)) == v, "reassembly");
    CHECK(hi32_64(0xCAFEBABE & 0xFFFFFFFF) == 0, "hi32 of a low word");
}

int main(void) {
    test_umulHi_matchesBigInteger();
    test_udiv_urem_unsignedSemantics();
    test_ucmp_isMinusOneZeroPlusOne_acrossSignBoundary();
    test_clz_definedAtZeroAndBoundaries();
    test_ushr_isLogicalNotArithmetic();
    test_hi32_lo32_splitDword();
    if (failures != 0) {
        fprintf(stderr, "test_tier0: %d failures\n", failures);
        return 1;
    }
    printf("test_tier0: OK\n");
    return 0;
}

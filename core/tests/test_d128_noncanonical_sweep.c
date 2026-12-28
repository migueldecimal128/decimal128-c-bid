// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Non-canonical operands, swept (D8, c-bid-migration-workorder.md; csharp-bid's
// NonCanonicalSweepTests). For every operation f and every non-canonical pattern m,
// f of the raw pattern equals f of its canonical encoding (IEEE 754-2019 Section
// 3.5.2): the fast paths take only canonical finite operands and the slow paths
// canonicalize theirs at entry. The Section 5.5.1 copy operations do the opposite:
// they pass the bits through. BID ingress and egress are the identity.

#include <string.h>

#include "core_test.h"
#include "D128ArithAdd.h"
#include "D128ArithCompare.h"
#include "D128ArithDiv.h"
#include "D128ArithFma.h"
#include "D128ArithMul.h"
#include "D128ArithSub.h"
#include "D128CodecBid.h"
#include "D128CodecDpd.h"
#include "D128Compound.h"
#include "D128Exp.h"
#include "D128HashKey.h"
#include "D128Hyperbolic.h"
#include "D128Hypot.h"
#include "D128InverseTrig.h"
#include "D128Log.h"
#include "D128LogBScaleB.h"
#include "D128LogP1ExpM1.h"
#include "D128MinMax.h"
#include "D128NextUpDown.h"
#include "D128NonComputational.h"
#include "D128Pow.h"
#include "D128Pown.h"
#include "D128Powr.h"
#include "D128Print.h"
#include "D128RSqrt.h"
#include "D128Rootn.h"
#include "D128Sqrt.h"
#include "D128StripTrailingZeros.h"
#include "D128ToIntegral.h"
#include "D128TotalOrder.h"
#include "D128Trig.h"
#include "D128TrigPi.h"

static int64_t caseAHi(int sign, int biasedE, int64_t coeffHi49) {
    return (int64_t)(((uint64_t)sign << 63) | ((uint64_t)biasedE << 49) | (uint64_t)coeffHi49);
}

static int64_t caseBHi(int sign, int biasedE, int64_t t47) {
    return (int64_t)(((uint64_t)sign << 63) | (UINT64_C(3) << 61) | ((uint64_t)biasedE << 47) | (uint64_t)t47);
}

#define TEN_POW_34_HI INT64_C(0x0001ED09BEAD87C0)
#define TEN_POW_34_LO INT64_C(0x378D8E6400000000)
#define PAYLOAD_MAX_HI INT64_C(0x0000314DC6448D93) // 10^33 - 1
#define PAYLOAD_MAX_LO INT64_C(0x38C15B09FFFFFFFF)

// Every non-canonical class, both signs, exponent extremes.
#define MAX_MUTANTS 64
static D128 mutants[MAX_MUTANTS];
static int nMutants = 0;

static void addMutant(int64_t lo, int64_t hi) {
    D128 m = d128_make(lo, hi);
    demand("sweep: a mutant is canonical", !d128_isCanonical(m));
    mutants[nMutants++] = m;
}

static void makeMutants(void) {
    static const int exponents[] = {0, 3000, 6176, 12287};
    for (int sign = 0; sign <= 1; sign++) {
        for (size_t e = 0; e < sizeof exponents / sizeof exponents[0]; e++) {
            int biasedE = exponents[e];
            addMutant(TEN_POW_34_LO, caseAHi(sign, biasedE, TEN_POW_34_HI));               // Case A: exactly 10^34
            addMutant(-1, caseAHi(sign, biasedE, D128_HI64_COEFF_MASK));                   // Case A: 2^113 - 1
            addMutant((int64_t)UINT64_C(0xDEADBEEFDEADBEEF), caseBHi(sign, biasedE, INT64_C(0x3FFFFFFFFFFF))); // Case B, junk T
            addMutant(0, caseBHi(sign, biasedE, 0));                                       // Case B, zero T
        }
        int64_t infPrefix = (int64_t)(((uint64_t)sign << 63) | (UINT64_C(0x1E) << 58));
        addMutant(-1, infPrefix | ((INT64_C(1) << 46) - 1));                               // Inf, junk T
        addMutant(0, infPrefix | (INT64_C(0x7FF) << 46));                                  // Inf, junk G5..G16
        int64_t nanPrefix = (int64_t)(((uint64_t)sign << 63) | (UINT64_C(0x1F) << 58));
        addMutant(PAYLOAD_MAX_LO + 1, nanPrefix | PAYLOAD_MAX_HI);                         // qNaN payload 10^33
        addMutant(5, nanPrefix | (INT64_C(0x7FF) << 46));                                  // qNaN junk G, payload 5
        addMutant(5, nanPrefix | (INT64_C(1) << 57) | (INT64_C(0x7FF) << 46));             // sNaN junk G, payload 5
    }
}

// Canonical partners spanning the interesting classes.
static const char *const PARTNERS[] = {
    "1", "-123.456", "0", "0E-6100", "1E-6176", "9999999999999999999999999999999999E+6111", "Infinity", "NaN",
    "0.5", "-2",
};
#define N_PARTNERS (sizeof PARTNERS / sizeof PARTNERS[0])

static bool same(D128 a, D128 b) { return d128_bitwiseEQ(a, b); }

#define SAME(expected, actual, what, i)                                                                       \
    do {                                                                                                     \
        D128 e_ = (expected), a_ = (actual);                                                                 \
        CHECK(same(e_, a_), "%s mutant %d: expected %016llx:%016llx got %016llx:%016llx", (what), (i),        \
              (unsigned long long)d128_rawHi64(e_), (unsigned long long)d128_rawLo64(e_),                    \
              (unsigned long long)d128_rawHi64(a_), (unsigned long long)d128_rawLo64(a_));                    \
    } while (0)

typedef D128 (*BinaryOp)(D128, D128);
typedef D128 (*UnaryOp)(D128);

static D128 add_(D128 x, D128 y) { return d128_add_tte(x, y); }
static D128 addRnd_(D128 x, D128 y) { return d128_add_rnd(x, y, ROUND_TOWARD_NEGATIVE); }
static D128 sub_(D128 x, D128 y) { return d128_subtract_tte(x, y); }
static D128 subRnd_(D128 x, D128 y) { return d128_subtract_rnd(x, y, ROUND_TOWARD_POSITIVE); }
static D128 mul_(D128 x, D128 y) { return d128_multiply_tte(x, y); }
static D128 mulRnd_(D128 x, D128 y) { return d128_multiply_rnd(x, y, ROUND_TOWARD_ZERO); }
static D128 div_(D128 x, D128 y) { return d128_divide_tte(x, y); }
static D128 quantize_(D128 x, D128 y) { return d128_quantize_tte(x, y); }
static D128 pow_(D128 x, D128 y) { return d128_pow_tte(x, y); }
static D128 powr_(D128 x, D128 y) { return d128_powr_tte(x, y); }
static D128 hypot_(D128 x, D128 y) { return d128_hypot_tte(x, y); }
static D128 atan2_(D128 x, D128 y) { return d128_atan2_tte(x, y); }

static const struct { const char *name; BinaryOp f; } BINARY[] = {
    {"add", add_}, {"addRnd", addRnd_}, {"sub", sub_}, {"subRnd", subRnd_}, {"mul", mul_}, {"mulRnd", mulRnd_},
    {"div", div_}, {"quantize", quantize_}, {"divideInteger", d128_divideInteger},
    {"remainderTrunc", d128_remainderTrunc}, {"remainderNear", d128_remainderNear}, {"min", d128_minimum},
    {"max", d128_maximum}, {"minMag", d128_minimumMagnitude}, {"maxMagNum", d128_maximumMagnitudeNumber},
    {"pow", pow_}, {"powr", powr_}, {"hypot", hypot_}, {"atan2", atan2_},
};

static D128 square_(D128 x) { return d128_square_tte(x); }
static D128 strip_(D128 x) { return d128_stripTrailingZeros(x, 34); }
static D128 nextUp_(D128 x) { return d128_nextUp_ctxnull(x, NULL); }
static D128 nextDown_(D128 x) { return d128_nextDown_ctxnull(x, NULL); }
static D128 logB_(D128 x) { return d128_logB_ctxnull(x, NULL); }
static D128 scaleB_(D128 x) { return d128_scaleB_ctxnull(x, 3, NULL); }
static D128 pownP3_(D128 x) { return d128_pown_tte(x, 3); }
static D128 pownM2_(D128 x) { return d128_pown_tte(x, -2); }
static D128 rootnP3_(D128 x) { return d128_rootn_tte(x, 3); }
static D128 rootnM2_(D128 x) { return d128_rootn_tte(x, -2); }
static D128 compound_(D128 x) { return d128_compound_tte(x, 4); }
static D128 roundRnd_(D128 x) { return d128_roundToIntegral_rnd(x, ROUND_TOWARD_POSITIVE); }

static const struct { const char *name; UnaryOp f; } UNARY[] = {
    {"square", square_}, {"roundToIntegral", d128_roundToIntegral}, {"roundToIntegralRnd", roundRnd_},
    {"stripTrailingZeros", strip_}, {"nextUp", nextUp_}, {"nextDown", nextDown_}, {"logB", logB_},
    {"scaleB+3", scaleB_}, {"sqrt", d128_sqrt_tte}, {"rSqrt", d128_rSqrt_tte}, {"exp", d128_exp_tte},
    {"exp10", d128_exp10_tte}, {"expm1", d128_expm1_tte}, {"log", d128_log_tte}, {"log10", d128_log10_tte},
    {"logp1", d128_logp1_tte}, {"pown+3", pownP3_}, {"pown-2", pownM2_}, {"rootn+3", rootnP3_},
    {"rootn-2", rootnM2_}, {"compound+4", compound_}, {"sin", d128_sin_tte}, {"sinPi", d128_sinPi_tte},
    {"atan", d128_atan_tte}, {"sinh", d128_sinh_tte},
};

static void test_binaryOps(void) {
    for (int i = 0; i < nMutants; i++) {
        D128 m = mutants[i], mc = d128_canonicalized(m);
        for (size_t k = 0; k < sizeof BINARY / sizeof BINARY[0]; k++) {
            for (size_t j = 0; j < N_PARTNERS; j++) {
                D128 p = dec(PARTNERS[j]);
                SAME(BINARY[k].f(mc, p), BINARY[k].f(m, p), BINARY[k].name, i);
                SAME(BINARY[k].f(p, mc), BINARY[k].f(p, m), BINARY[k].name, i);
            }
            for (int j = 0; j < nMutants; j++) {
                SAME(BINARY[k].f(mc, d128_canonicalized(mutants[j])), BINARY[k].f(m, mutants[j]), BINARY[k].name, i);
            }
        }
    }
}

static void test_fma(void) {
    for (int i = 0; i < nMutants; i++) {
        D128 m = mutants[i], mc = d128_canonicalized(m);
        for (size_t j = 0; j < N_PARTNERS; j++) {
            D128 p = dec(PARTNERS[j]);
            for (size_t k = 0; k < N_PARTNERS; k++) {
                D128 q = dec(PARTNERS[k]);
                SAME(d128_fma_tte(mc, p, q), d128_fma_tte(m, p, q), "fma(m, p, q)", i);
                SAME(d128_fma_tte(p, mc, q), d128_fma_tte(p, m, q), "fma(p, m, q)", i);
                SAME(d128_fma_tte(p, q, mc), d128_fma_tte(p, q, m), "fma(p, q, m)", i);
                SAME(d128_fma_rnd(p, q, mc, ROUND_TOWARD_NEGATIVE), d128_fma_rnd(p, q, m, ROUND_TOWARD_NEGATIVE),
                     "fmaRnd(p, q, m)", i);
            }
        }
    }
}

static void test_unaryOps(void) {
    for (int i = 0; i < nMutants; i++) {
        D128 m = mutants[i], mc = d128_canonicalized(m);
        for (size_t k = 0; k < sizeof UNARY / sizeof UNARY[0]; k++) {
            SAME(UNARY[k].f(mc), UNARY[k].f(m), UNARY[k].name, i);
        }
    }
}

static void test_predicatesAndScalars(void) {
    for (int i = 0; i < nMutants; i++) {
        D128 m = mutants[i], mc = d128_canonicalized(m);
        CHECK(d128_isCanonical(mc), "mutant %d: canonicalized is not canonical", i);
        for (size_t j = 0; j < N_PARTNERS; j++) {
            D128 p = dec(PARTNERS[j]);
            CHECK(d128_cmp754Quiet(mc, p) == d128_cmp754Quiet(m, p), "comparePartial(m, p) mutant %d", i);
            CHECK(d128_cmp754Quiet(p, mc) == d128_cmp754Quiet(p, m), "comparePartial(p, m) mutant %d", i);
            CHECK(d128_cmpTotal(mc, p) == d128_cmpTotal(m, p), "compareTotal(m, p) mutant %d", i);
            CHECK(d128_cmpTotal(p, mc) == d128_cmpTotal(p, m), "compareTotal(p, m) mutant %d", i);
            CHECK(d128_isSameQuantum(mc, p) == d128_isSameQuantum(m, p), "isSameQuantum mutant %d", i);
        }
        for (int j = 0; j < nMutants; j++) {
            CHECK(d128_cmpTotal(mc, d128_canonicalized(mutants[j])) == d128_cmpTotal(m, mutants[j]),
                  "compareTotal(m, m2) mutant %d", i);
        }
        CHECK(strcmp(fmt(mc, FORMAT_AUTO), fmt(m, FORMAT_AUTO)) == 0, "format auto mutant %d", i);
        CHECK(strcmp(fmt(mc, FORMAT_EXPONENTIAL), fmt(m, FORMAT_EXPONENTIAL)) == 0, "format exponential mutant %d", i);
        CHECK(d128_toInt64TowardZero_ctxnull(mc, NULL) == d128_toInt64TowardZero_ctxnull(m, NULL), "toInt64 mutant %d", i);
        CHECK(d128_fitsInt64(mc) == d128_fitsInt64(m), "fitsInt64 mutant %d", i);
        CHECK(d128_ieeeClass(mc) == d128_ieeeClass(m), "ieeeClass mutant %d", i);
        CHECK(d128_isZero(mc) == d128_isZero(m), "isZero mutant %d", i);
        CHECK(hashKey_equal(d128_hashKey(mc), d128_hashKey(m)), "hashKey mutant %d", i);
        U128 dm = dpd128Encode(m), dmc = dpd128Encode(mc);
        CHECK(dm.dw0 == dmc.dw0 && dm.dw1 == dmc.dw1, "dpd128Encode mutant %d", i);
    }
}

static void test_bidIdentity(void) {
    for (int i = 0; i < nMutants; i++) {
        D128 m = mutants[i];
        U128 raw = fromLoHi_128_64x64(d128_rawLo64(m), d128_rawHi64(m));
        D128 v = d128_from_bid128(raw);
        U128 back = d128_to_bid128(v);
        CHECK(back.dw0 == raw.dw0 && back.dw1 == raw.dw1, "BID round trip mutant %d", i);
        CHECK(!d128_isCanonical(v), "from_bid128 canonicalized mutant %d", i);
        SAME(m, bid128Decode(raw.dw1, raw.dw0), "bid128Decode", i);
    }
}

static void test_copyOpsPassBitsThrough(void) {
    D128 minusOne = dec("-1");
    for (int i = 0; i < nMutants; i++) {
        D128 m = mutants[i];
        SAME(d128_make(d128_rawLo64(m), d128_rawHi64(m) ^ D128_HI64_SIGN), d128_negate(m), "negate", i);
        SAME(d128_make(d128_rawLo64(m), d128_rawHi64(m) & ~D128_HI64_SIGN), d128_abs(m), "abs", i);
        SAME(m, d128_copy(m), "copy", i);
        SAME(d128_make(d128_rawLo64(m), d128_rawHi64(m) | D128_HI64_SIGN), d128_copySign(m, minusOne), "copySign", i);
    }
}

int main(void) {
    makeMutants();
    test_binaryOps();
    test_fma();
    test_unaryOps();
    test_predicatesAndScalars();
    test_bidIdentity();
    test_copyOpsPassBitsThrough();
    return finish("test_d128_noncanonical_sweep");
}

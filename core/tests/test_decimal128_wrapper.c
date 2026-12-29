// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Exercises the public surface end-to-end, through the umbrella header only
// (decimal128.h) -- this is the API a real consumer sees, sitting on top of the
// validated Core. C's wrapper is that header: the free d128_* functions over
// the D128 value struct, with the modifier last (`ctx.add(a, b)` ==
// `d128_add_ctx(a, b, &ctx)`).

#include <stdlib.h>

#include "wrapper_test.h"

// A fresh ties-to-even context over its own flag sink.
#define NEW_CTX(name, rnd)        \
    Flags name##Flags = flags_make(); \
    Context name = context_make(rnd, &name##Flags)

static bool noFlags(const Context *ctx) { return flags_raw(ctx->flags) == 0; }

static void test_constructFromInt(void) {
    CHECK(strcmp(str(num(42), FORMAT_AUTO), "42") == 0, "42");
    CHECK(strcmp(str(num(-7), FORMAT_AUTO), "-7") == 0, "-7");
    CHECK(d128_isZero(num(0)), "0 is zero");
}

static void test_parseValidAndInvalid(void) {
    D128 v;
    CHECK(d128_parse(&v, "3.14") && strcmp(str(v, FORMAT_AUTO), "3.14") == 0, "3.14");
    CHECK(d128_parse(&v, "-1E+10"), "-1E+10");
    CHECK(!d128_parse(&v, "not a number"), "not a number");
}

static void test_constructionFromValueAndString(void) {
    D128 a = num(100), b = dec("2.5");
    CHECK(eq(a, d128_fromInt64(100)), "100");
    CHECK(strcmp(str(b, FORMAT_AUTO), "2.5") == 0, "2.5");
}

static void test_arithmetic(void) {
    // The headline decimal property: 0.1 + 0.2 is exactly 0.3.
    CHECK(strcmp(str(d128_add_tte(dec("0.1"), dec("0.2")), FORMAT_AUTO), "0.3") == 0, "0.1 + 0.2");
    CHECK(eq(d128_multiply_tte(num(6), num(7)), num(42)), "6 * 7");
    CHECK(eq(d128_subtract_tte(num(10), num(3)), num(7)), "10 - 3");
    CHECK(eq(d128_divide_tte(num(1), num(4)), dec("0.25")), "1 / 4");
}

static void test_accumulation(void) {
    D128 acc = num(0);
    acc = d128_add_tte(acc, num(5));
    acc = d128_subtract_tte(acc, num(2));
    acc = d128_multiply_tte(acc, num(4));
    CHECK(eq(acc, num(12)), "accumulated 12");
}

static int byComparePartial(const void *a, const void *b) {
    return d128_cmp754Quiet(*(const D128 *)a, *(const D128 *)b) - CMP754_EQ;
}

static void test_comparingAndSorting(void) {
    D128 v[5] = {num(3), num(1), num(2), num(-5), num(10)};
    qsort(v, 5, sizeof v[0], byComparePartial);
    const int64_t want[5] = {-5, 1, 2, 3, 10};
    for (int i = 0; i < 5; i++) { CHECK(eq(v[i], num(want[i])), "sorted[%d]", i); }
    CHECK(d128_isLess(num(1), num(2)), "1 < 2");
    CHECK(eq(d128_zero(false, 0), num(0)), "zero == 0");
}

static void test_ieeeEqualitySemantics(void) {
    // +0 == -0, and NaN != NaN, matching double.
    CHECK(eq(num(0), d128_negate(num(0))), "+0 == -0");
    CHECK(!eq(qnan(), qnan()), "NaN != NaN");
    CHECK(!d128_isLess(qnan(), num(1)), "!(NaN < 1)");
}

static void test_signAndMagnitude(void) {
    CHECK(strcmp(str(d128_negate(num(3)), FORMAT_AUTO), "-3") == 0, "-3");
    CHECK(eq(d128_abs(num(-9)), num(9)), "|-9|");
    D128 v = d128_negate(num(4));
    CHECK(eq(v, num(-4)), "negate 4");
}

static void test_classification(void) {
    CHECK(d128_isInfinite(d128_infinity(false)), "+inf");
    CHECK(d128_isInfinite(d128_negate(d128_infinity(false))), "-inf");
    CHECK(d128_isNaN(qnan()), "NaN");
    CHECK(d128_isSignaling(snan()), "sNaN");
    CHECK(d128_isFinite(num(0)), "0 finite");
    CHECK(d128_isSignMinus(num(-1)), "-1 minus");
    CHECK(!d128_isSignMinus(num(1)), "1 plus");
}

static void test_roundingModeBridge(void) {
    D128 third = d128_divide_rnd(num(1), num(3), ROUND_TOWARD_ZERO);
    // Toward-zero keeps the last digit a 3, never rounding the tail up.
    CHECK(hasSuffix(str(third, FORMAT_AUTO), "3"), "toward zero: %s", str(third, FORMAT_AUTO));
    D128 up = d128_divide_rnd(num(1), num(3), ROUND_TOWARD_POSITIVE);
    CHECK(hasSuffix(str(up, FORMAT_AUTO), "4"), "toward positive: %s", str(up, FORMAT_AUTO));
}

static void test_formatStyles(void) {
    D128 v = dec("1500");
    CHECK(strcmp(str(v, FORMAT_AUTO), "1500") == 0, "auto");
    CHECK(strcmp(str(v, FORMAT_EXPONENTIAL), "1.500E+3") == 0, "exponential");
    CHECK(strcmp(str(v, FORMAT_COEFFICIENT_QEXP), "1500E+0") == 0, "coefficient-exponent");
    CHECK(strcmp(str(v, FORMAT_INTEL_LIBBID), "+1500E+0") == 0, "Intel libbid");
    CHECK(strcmp(str(dec("-0.050"), FORMAT_INTEL_LIBBID), "-50E-3") == 0, "Intel libbid negative");
    CHECK(strcmp(str(dec("-Infinity"), FORMAT_INTEL_LIBBID), "-Inf") == 0, "Intel libbid infinity");
    CHECK(strcmp(str(dec("NaN12"), FORMAT_INTEL_LIBBID), "+NaN") == 0, "Intel libbid NaN, no payload");
    CHECK(strcmp(str(dec("-sNaN"), FORMAT_INTEL_LIBBID), "-SNaN") == 0, "Intel libbid sNaN");
    // Engineering keeps a value within plain range as-is (it only forces an
    // exponent -- a multiple of 3 -- once out of plain range).
    CHECK(strcmp(str(v, FORMAT_ENGINEERING), "1500") == 0, "engineering");

    D128 w = dec("0.00001234");
    CHECK(strcmp(str(w, FORMAT_EXPONENTIAL), "1.234E-5") == 0, "exponential small");
    CHECK(strcmp(str(w, FORMAT_AUTO), "0.00001234") == 0, "auto small");
}

static int64_t rawOf(Exception754 e) {
    Flags f = flags_make();
    flags_set(&f, e);
    return flags_raw(&f);
}

static void test_decimalFlagsBitLayout(void) {
    // Raw bit positions are load-bearing: they equal the Exception754 ordering
    // so a snapshot crosses as a bare int.
    CHECK(rawOf(EXC754_INVALID_OPERATION) == 1 << 0, "invalidOperation");
    CHECK(rawOf(EXC754_DIVISION_BY_ZERO) == 1 << 1, "divisionByZero");
    CHECK(rawOf(EXC754_OVERFLOW) == 1 << 2, "overflow");
    CHECK(rawOf(EXC754_UNDERFLOW) == 1 << 3, "underflow");
    CHECK(rawOf(EXC754_INEXACT) == 1 << 4, "inexact");
}

static void test_decimalFlagsSetAlgebra(void) {
    Flags f = flags_make();
    flags_set(&f, EXC754_INEXACT);
    flags_set(&f, EXC754_OVERFLOW);
    CHECK(flags_isSet(&f, EXC754_OVERFLOW), "contains overflow");
    CHECK(!flags_isSet(&f, EXC754_UNDERFLOW), "lacks underflow");
    CHECK(flags_raw(&f) == ((1 << 4) | (1 << 2)), "raw");
    flags_set(&f, EXC754_UNDERFLOW);
    CHECK(flags_isSet(&f, EXC754_UNDERFLOW), "inserted underflow");
    // Round-trips through the raw int the core boundary hands back.
    Flags g = {flags_raw(&f)};
    CHECK(flags_eq(&f, &g), "raw round trip");
    Flags empty = flags_make();
    CHECK(flags_raw(&empty) == 0, "empty");
}

static void test_contextAccumulatesAndClearsFlags(void) {
    NEW_CTX(ctx, ROUND_TIES_TO_EVEN);
    CHECK(noFlags(&ctx), "fresh");

    // 1/3 is inexact.
    (void)d128_divide_ctx(num(1), num(3), &ctx);
    CHECK(context_isSet(&ctx, EXC754_INEXACT), "1/3 inexact");

    flags_clearAll(ctx.flags);
    CHECK(noFlags(&ctx), "cleared");

    // An exact operation raises nothing.
    (void)d128_add_ctx(num(2), num(2), &ctx);
    CHECK(noFlags(&ctx), "2+2 raised");
}

static void test_contextSignalsDivisionByZero(void) {
    NEW_CTX(ctx, ROUND_TIES_TO_EVEN);
    D128 result = d128_divide_ctx(num(1), num(0), &ctx);
    CHECK(d128_isInfinite(result), "1/0 infinite");
    CHECK(context_isSet(&ctx, EXC754_DIVISION_BY_ZERO), "divisionByZero");
}

static void test_contextRoundingDirects(void) {
    // Same operation, two directions, through a context.
    NEW_CTX(down, ROUND_TOWARD_ZERO);
    NEW_CTX(up, ROUND_TOWARD_POSITIVE);
    D128 a = d128_divide_ctx(num(2), num(3), &down);
    D128 b = d128_divide_ctx(num(2), num(3), &up);
    CHECK(hasSuffix(str(a, FORMAT_AUTO), "6"), "0.666...6 truncated");
    CHECK(hasSuffix(str(b, FORMAT_AUTO), "7"), "rounded up");
    CHECK(context_isSet(&down, EXC754_INEXACT), "inexact");
}

// MARK: - Broadened op coverage

static void test_squareRootAndFma(void) {
    CHECK(eq(d128_sqrt_tte(num(144)), num(12)), "sqrt 144");
    CHECK(eq(d128_sqrt_tte(num(9)), num(3)), "sqrt 9");
    // 2*3 + 1 with a single rounding.
    CHECK(eq(d128_fma_tte(num(2), num(3), num(1)), num(7)), "fma");

    NEW_CTX(ctx, ROUND_TIES_TO_EVEN);
    (void)d128_sqrt_ctx(num(2), &ctx); // sqrt 2 is inexact
    CHECK(context_isSet(&ctx, EXC754_INEXACT), "sqrt 2 inexact");
}

static void test_transcendentals(void) {
    CHECK(eq(d128_exp_tte(num(0)), num(1)), "e^0 = 1");
    CHECK(eq(d128_exp10_tte(num(2)), num(100)), "10^2 = 100");
    CHECK(eq(d128_log_tte(num(1)), num(0)), "ln 1 = 0");
    CHECK(eq(d128_log10_tte(dec("1000")), num(3)), "log10 1000 = 3");
}

static void test_remainders(void) {
    // Truncating: quotient toward zero (5/3 -> 1, rem 2).
    CHECK(eq(d128_remainderTrunc(num(5), num(3)), num(2)), "remainderTrunc");
    // IEEE nearest: quotient to nearest even (5/3 -> 2, rem -1).
    CHECK(eq(d128_remainderNear(num(5), num(3)), num(-1)), "remainderNear");
}

static void test_roundToIntegral(void) {
    CHECK(eq(d128_roundToIntegral(dec("2.5")), num(2)), "2.5 ties to even");
    CHECK(eq(d128_roundToIntegral(dec("3.5")), num(4)), "3.5 ties to even");
    CHECK(eq(d128_roundToIntegral_rnd(dec("2.5"), ROUND_TOWARD_ZERO), num(2)), "toward zero");
    CHECK(eq(d128_roundToIntegral_rnd(dec("2.5"), ROUND_TOWARD_POSITIVE), num(3)), "toward positive");

    NEW_CTX(ctx, ROUND_TIES_TO_EVEN);
    (void)d128_roundToIntegralSignalInexact(dec("2.5"), &ctx);
    CHECK(context_isSet(&ctx, EXC754_INEXACT), "inexact");
}

static void test_adjacentValues(void) {
    CHECK(d128_isGreater(d128_nextUp_ctxnull(num(1), NULL), num(1)), "nextUp");
    CHECK(d128_isLess(d128_nextDown_ctxnull(num(1), NULL), num(1)), "nextDown");
}

static void test_scaleAndQuantum(void) {
    CHECK(eq(d128_scaleB_ctxnull(num(5), 2, NULL), num(500)), "scaleB");
    D128 v = dec("2.5");
    CHECK(strcmp(str(d128_quantize_tte(v, dec("0.1")), FORMAT_AUTO), "2.5") == 0, "quantize 0.1");
    CHECK(strcmp(str(d128_quantize_tte(v, num(1)), FORMAT_AUTO), "2") == 0, "quantize 1, ties to even");
    CHECK(d128_isSameQuantum(v, dec("0.1")), "same quantum");
    CHECK(!d128_isSameQuantum(v, num(1)), "different quantum");
}

static void test_minMax(void) {
    CHECK(eq(d128_minimum(num(2), num(5)), num(2)), "minimum");
    CHECK(eq(d128_maximum(num(2), num(5)), num(5)), "maximum");
    CHECK(eq(d128_minimumMagnitude(num(-3), num(2)), num(2)), "minimumMagnitude");
    CHECK(eq(d128_maximumMagnitude(num(-3), num(2)), num(-3)), "maximumMagnitude");
    // NaN propagates (IEEE 754-2019 minimum/maximum).
    CHECK(d128_isNaN(d128_minimum(qnan(), num(5))), "NaN propagates");
}

static void test_finerClassification(void) {
    CHECK(d128_isNormal(num(1)), "1 normal");
    CHECK(!d128_isNormal(num(0)), "0 not normal");
    CHECK(d128_isCanonical(num(1)), "canonical");
    CHECK(!d128_isSubnormal(num(1)), "1 not subnormal");
    D128 v;
    CHECK(d128_parse(&v, "1E-6176") && d128_isSubnormal(v), "1E-6176 subnormal");
}

static void test_totalOrderAndCopySign(void) {
    CHECK(d128_isTotallyOrdered(num(1), num(2)), "1 <= 2");
    CHECK(!d128_isTotallyOrdered(num(2), num(1)), "!(2 <= 1)");
    // NaN is greatest in total order.
    CHECK(d128_isTotallyOrdered(num(1), qnan()), "1 <= NaN");

    CHECK(eq(d128_copySign(num(5), num(-1)), num(-5)), "copySign -");
    CHECK(eq(d128_copySign(num(-5), num(1)), num(5)), "copySign +");
}

static void test_threeWayCompare(void) {
    CHECK(d128_cmp754Quiet(num(1), num(2)) == CMP754_LT, "1 < 2");
    CHECK(d128_cmp754Quiet(num(2), num(2)) == CMP754_EQ, "2 == 2");
    CHECK(d128_cmp754Quiet(num(3), num(2)) == CMP754_GT, "3 > 2");
    CHECK(d128_cmp754Quiet(qnan(), num(1)) == CMP754_UNORDERED, "NaN unordered");
    // Cohorts compare numerically equal under the IEEE compare.
    CHECK(d128_cmp754Quiet(dec("1.0"), dec("1.00")) == CMP754_EQ, "cohorts equal");
}

static void test_compareSignalsOnNaN(void) {
    // Quiet compare: a *quiet* NaN does not signal; a signaling NaN does.
    NEW_CTX(q, ROUND_TIES_TO_EVEN);
    (void)d128_cmp754Quiet_ctx(qnan(), num(1), &q);
    CHECK(noFlags(&q), "quiet NaN signaled");

    NEW_CTX(s, ROUND_TIES_TO_EVEN);
    (void)d128_cmp754Quiet_ctx(snan(), num(1), &s);
    CHECK(context_isSet(&s, EXC754_INVALID_OPERATION), "sNaN did not signal");

    // Signaling compare: even a quiet NaN signals.
    NEW_CTX(sig, ROUND_TIES_TO_EVEN);
    int r = d128_cmp754Signaling_ctx(qnan(), num(1), &sig);
    CHECK(r == CMP754_UNORDERED, "unordered");
    CHECK(context_isSet(&sig, EXC754_INVALID_OPERATION), "signaling compare did not signal");
}

static void test_totalOrderingThreeWay(void) {
    // memcmp-style: negative / 0 / positive.
    CHECK(d128_cmpTotal(num(1), num(2)) < 0, "1 < 2");
    CHECK(d128_cmpTotal(num(2), num(2)) == 0, "2 == 2");
    // Distinct cohorts are NOT equal under total order (it never returns
    // unordered, and it distinguishes 1.0 from 1.00).
    CHECK(d128_cmpTotal(dec("1.0"), dec("1.00")) != 0, "cohorts distinct");
    // Magnitude total order ignores sign.
    CHECK(d128_cmpTotalMag(num(-5), num(5)) == 0, "magnitude");
}

static void test_ieeePredicates(void) {
    CHECK(d128_isEqual(num(1), num(1)), "1 == 1");
    CHECK(d128_isLess(num(1), num(2)), "1 < 2");
    CHECK(d128_isLessEqual(num(2), num(2)), "2 <= 2");
    CHECK(d128_isUnordered(qnan(), num(1)), "NaN unordered");
    CHECK(!d128_isUnordered(num(1), num(2)), "1, 2 ordered");
    // NaN is unequal and not less-than anything.
    CHECK(!d128_isEqual(qnan(), qnan()), "NaN != NaN");
    CHECK(!d128_isLess(qnan(), num(1)), "!(NaN < 1)");
}

static void test_integerDivisionAndRemainder(void) {
    CHECK(eq(d128_divideInteger(num(7), num(2)), num(3)), "7 div 2");
    NEW_CTX(ctx, ROUND_TIES_TO_EVEN);
    D128 r = d128_remainderNear_ctx(num(7), num(0), &ctx);
    CHECK(d128_isNaN(r), "remainderNear(7, 0) NaN");
    CHECK(context_isSet(&ctx, EXC754_INVALID_OPERATION), "invalidOperation");
}

static void test_minMaxNumberIgnoresNaN(void) {
    // "Number" forms return the number when one operand is NaN...
    CHECK(eq(d128_maximumNumber(qnan(), num(5)), num(5)), "maximumNumber");
    CHECK(eq(d128_minimumNumber(num(2), qnan()), num(2)), "minimumNumber");
    // ...whereas the propagating forms yield NaN.
    CHECK(d128_isNaN(d128_maximum(qnan(), num(5))), "maximum propagates");
}

static void test_contextParseIEEE(void) {
    D128 v;
    // Valid, in-precision: exact, no flags.
    NEW_CTX(ctx, ROUND_TIES_TO_EVEN);
    CHECK(d128_parse_ctx(&v, "3.14", &ctx) && strcmp(str(v, FORMAT_AUTO), "3.14") == 0, "3.14");
    CHECK(noFlags(&ctx), "3.14 raised");

    // Over-precision literal (35 digits) is rounded -> inexact.
    NEW_CTX(ctxRound, ROUND_TIES_TO_EVEN);
    (void)d128_parse_ctx(&v, "1.0000000000000000000000000000000005", &ctxRound);
    CHECK(d128_isFinite(v), "finite");
    CHECK(context_isSet(&ctxRound, EXC754_INEXACT), "inexact");

    // Malformed input -> failure + invalidOperation (never a trap). C's seam is
    // bool + out-param; d128_parseOrNaN is the NaN-yielding form.
    NEW_CTX(ctxBad, ROUND_TIES_TO_EVEN);
    CHECK(!d128_parse_ctx(&v, "not a number", &ctxBad), "malformed accepted");
    CHECK(context_isSet(&ctxBad, EXC754_INVALID_OPERATION), "malformed -> invalidOperation");
    CHECK(d128_isNaN(d128_parseOrNaN("not a number")), "parseOrNaN -> NaN");

    // Rounding direction governs the over-precision rounding.
    NEW_CTX(up, ROUND_TOWARD_POSITIVE);
    (void)d128_parse_ctx(&v, "1.0000000000000000000000000000000001", &up);
    CHECK(hasSuffix(str(v, FORMAT_AUTO), "1"), "rounded up at the 34th digit: %s", str(v, FORMAT_AUTO));
}

static void test_classAndQuantumExponent(void) {
    CHECK(d128_ieeeClass(num(1)) == CLASS_POSITIVE_NORMAL, "+normal");
    CHECK(d128_ieeeClass(num(-1)) == CLASS_NEGATIVE_NORMAL, "-normal");
    CHECK(d128_ieeeClass(num(0)) == CLASS_POSITIVE_ZERO, "+0");
    CHECK(d128_ieeeClass(d128_negate(num(0))) == CLASS_NEGATIVE_ZERO, "-0");
    CHECK(d128_ieeeClass(d128_infinity(false)) == CLASS_POSITIVE_INFINITY, "+inf");
    CHECK(d128_ieeeClass(qnan()) == CLASS_QUIET_NAN, "qNaN");
    CHECK(d128_ieeeClass(snan()) == CLASS_SIGNALING_NAN, "sNaN");
    CHECK(d128_ieeeClass(dec("1E-6176")) == CLASS_POSITIVE_SUBNORMAL, "+subnormal");

    // Quantum exponent = the value's decimal (stored) exponent.
    CHECK(d128_quantumInt_ctxnull(dec("1.00"), NULL) == -2, "1.00");
    CHECK(d128_quantumInt_ctxnull(dec("1E5"), NULL) == 5, "1E5");
    // NaN is an invalid quantum query.
    NEW_CTX(ctx, ROUND_TIES_TO_EVEN);
    (void)d128_quantumInt_ctxnull(qnan(), &ctx);
    CHECK(context_isSet(&ctx, EXC754_INVALID_OPERATION), "NaN quantum");
}

// The fallible-exact conversion (WrapperLayer.md §4.8(b)) at the C seam: an
// exact integer in range converts, anything else fails.
static bool int64Exactly(D128 x, int64_t *out) {
    if (!d128_fitsInt64(x) || !d128_isExactIntegral(x)) { return false; }
    *out = d128_toInt64TowardZero_ctxnull(x, NULL);
    return true;
}

static bool uint64Exactly(D128 x, uint64_t *out) {
    if (!d128_fitsUInt64(x) || !d128_isExactIntegral(x)) { return false; }
    *out = d128_toUInt64TowardZero_ctxnull(x, NULL);
    return true;
}

static void test_toInt64Conversions(void) {
    D128 threeSeven = dec("3.7"), twoFive = dec("2.5");

    // (a) Range guard: rounding-independent, range only (not integrality).
    CHECK(d128_fitsInt64(threeSeven), "fitsInt64 3.7");
    CHECK(d128_fitsUInt64(threeSeven), "fitsUInt64 3.7");
    CHECK(d128_fitsInt64(d128_negate(threeSeven)), "fitsInt64 -3.7");
    CHECK(!d128_fitsUInt64(d128_negate(threeSeven)), "negative nonzero");
    CHECK(!d128_fitsInt64(dec("1E100")), "1E100");
    CHECK(!d128_fitsInt64(qnan()), "NaN");

    // (b) Fallible-exact: succeeds only for exact integers in range.
    int64_t i = 0;
    uint64_t u = 0;
    CHECK(int64Exactly(num(3), &i) && i == 3, "3");
    CHECK(int64Exactly(num(-3), &i) && i == -3, "-3");
    CHECK(uint64Exactly(num(3), &u) && u == 3, "u 3");
    CHECK(!int64Exactly(threeSeven, &i), "fractional");
    CHECK(!uint64Exactly(num(-3), &u), "negative");
    CHECK(!int64Exactly(dec("1E100"), &i), "out of range");
    CHECK(!int64Exactly(qnan(), &i), "NaN");

    // (c) Directed forms round a fraction.
    CHECK(d128_toInt64TiesToEven_ctxnull(threeSeven, NULL) == 4, "3.7 -> 4");
    CHECK(d128_toInt64TiesToEven_ctxnull(twoFive, NULL) == 2, "2.5 ties to even");
    CHECK(d128_toInt64TowardPositive_ctxnull(twoFive, NULL) == 3, "2.5 toward positive");

    // The signal-inexact variant records a discarded fraction...
    NEW_CTX(ctx, ROUND_TIES_TO_EVEN);
    (void)d128_toInt64TiesToEvenSignalInexact_ctxnull(threeSeven, &ctx);
    CHECK(context_isSet(&ctx, EXC754_INEXACT), "inexact");
    // ...but an exact value raises nothing.
    NEW_CTX(ctxExact, ROUND_TIES_TO_EVEN);
    (void)d128_toInt64TiesToEvenSignalInexact_ctxnull(num(5), &ctxExact);
    CHECK(noFlags(&ctxExact), "exact raised");

    // Out-of-range is an invalid conversion.
    NEW_CTX(ctxRange, ROUND_TIES_TO_EVEN);
    (void)d128_toInt64TiesToEven_ctxnull(dec("1E100"), &ctxRange);
    CHECK(context_isSet(&ctxRange, EXC754_INVALID_OPERATION), "out of range");
}

static void test_bidDpdInterchange(void) {
    // Both encodings round-trip losslessly, preserving value AND cohort.
    const char *values[] = {"3.14", "-1E+10", "0", "-0", "1.00", "Infinity", "-Infinity", "NaN"};
    for (size_t k = 0; k < sizeof values / sizeof values[0]; k++) {
        D128 v = dec(values[k]);
        char raw[128];
        snprintf(raw, sizeof raw, "%s", str(v, FORMAT_COEFFICIENT_QEXP));
        CHECK(strcmp(str(d128_from_bid128(d128_to_bid128(v)), FORMAT_COEFFICIENT_QEXP), raw) == 0, "bid %s", values[k]);
        CHECK(strcmp(str(d128_from_dpd128(d128_to_dpd128(v)), FORMAT_COEFFICIENT_QEXP), raw) == 0, "dpd %s", values[k]);
    }
    // Cohort survives the round trip (1.00 stays 1.00, not 1).
    CHECK(strcmp(str(d128_from_dpd128(d128_to_dpd128(dec("1.00"))), FORMAT_AUTO), "1.00") == 0, "cohort");
    // The two encodings of the same value decode equal.
    CHECK(eq(d128_from_bid128(d128_to_bid128(num(42))), num(42)), "42");
}

static void test_stripTrailingZerosAndLogB(void) {
    CHECK(strcmp(str(d128_stripTrailingZeros(dec("1.200"), 34), FORMAT_AUTO), "1.2") == 0, "strip");
    CHECK(eq(d128_logB_ctxnull(dec("1000"), NULL), num(3)), "logB 1000 (adjusted exponent)");

    NEW_CTX(ctx, ROUND_TIES_TO_EVEN);
    D128 r = d128_logB_ctxnull(num(0), &ctx);
    CHECK(d128_isInfinite(r) && d128_isSignMinus(r), "logB(0) = -inf");
    CHECK(context_isSet(&ctx, EXC754_DIVISION_BY_ZERO), "divisionByZero");
}

int main(void) {
    test_constructFromInt();
    test_parseValidAndInvalid();
    test_constructionFromValueAndString();
    test_arithmetic();
    test_accumulation();
    test_comparingAndSorting();
    test_ieeeEqualitySemantics();
    test_signAndMagnitude();
    test_classification();
    test_roundingModeBridge();
    test_formatStyles();
    test_decimalFlagsBitLayout();
    test_decimalFlagsSetAlgebra();
    test_contextAccumulatesAndClearsFlags();
    test_contextSignalsDivisionByZero();
    test_contextRoundingDirects();
    test_squareRootAndFma();
    test_transcendentals();
    test_remainders();
    test_roundToIntegral();
    test_adjacentValues();
    test_scaleAndQuantum();
    test_minMax();
    test_finerClassification();
    test_totalOrderAndCopySign();
    test_threeWayCompare();
    test_compareSignalsOnNaN();
    test_totalOrderingThreeWay();
    test_ieeePredicates();
    test_integerDivisionAndRemainder();
    test_minMaxNumberIgnoresNaN();
    test_contextParseIEEE();
    test_classAndQuantumExponent();
    test_toInt64Conversions();
    test_bidDpdInterchange();
    test_stripTrailingZerosAndLogB();
    return finish("test_decimal128_wrapper");
}

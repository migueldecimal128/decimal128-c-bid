// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaDispatch.h"

#include <limits.h> // INT_MAX, INT_MIN
#include <stdlib.h> // strtoll
#include <string.h>

// The dispatch arm is the harness's maximal consumer of the Core: it invokes
// every public decimal128 operation. Building it with -DROSETTA_PUBLIC_API
// resolves the whole numeric API through the single public umbrella header
// (decimal128.h) instead of the granular engine headers -- the C analogue of
// the other ports' WrapperRosetta, validating that the curated public surface
// is complete enough to express the entire conformance corpus.
#ifdef ROSETTA_PUBLIC_API
#include "decimal128.h"
#else
#include "Comparison754.h"
#include "D128.h"
#include "D128ArithAdd.h"
#include "D128ArithSub.h"
#include "D128ArithCompare.h"
#include "D128ArithDiv.h"
#include "D128ArithFma.h"
#include "D128ArithMul.h"
#include "D128Compound.h"
#include "D128Exp.h"
#include "D128Log.h"
#include "D128LogBScaleB.h"
#include "D128CtxMinMax.h"
#include "D128MinMax.h"
#include "D128NextUpDown.h"
#include "D128NonComputational.h"
#include "D128Parse.h"
#include "D128Pow.h"
#include "D128Pown.h"
#include "D128Powr.h"
#include "D128Hypot.h"
#include "D128RSqrt.h"
#include "D128Print.h"
#include "D128Rootn.h"
#include "D128LogP1ExpM1.h"
#include "D128CodecBid.h"
#include "D128CodecDpd.h"
#include "D128Sqrt.h"
#include "D128StripTrailingZeros.h"
#include "D128ToIntegral.h"
#include "D128TotalOrder.h"
#endif
#include "RosettaCanonicalOp.h"
#include "RosettaDialect.h"
#include "RosettaIntelNormalize.h"
#include "RosettaRender.h"
#include "RosettaText.h"
#include "Verify.h"

// Decode operand i on the live ctx (left-to-right, so dectest parse flags
// accumulate in operand order).
// dectest's class names, indexed by the IEEE class code (Intel's bid128_class
// numbering: 0 sNaN ... 9 +Infinity).
static const char *dectestClassName(int cls) {
    switch (cls) {
    case 0: return "sNaN";
    case 1: return "NaN";
    case 2: return "-Infinity";
    case 3: return "-Normal";
    case 4: return "-Subnormal";
    case 5: return "-Zero";
    case 6: return "+Zero";
    case 7: return "+Subnormal";
    case 8: return "+Normal";
    case 9: return "+Infinity";
    }
    return "?class";
}

static D128 op(const RosettaCase *tc, Context *ctx, int i) {
    return rd_decodeOperand(tc->operands[i], tc->source, ctx);
}
static D128 op0(const RosettaCase *tc, Context *ctx) { return op(tc, ctx, 0); }

// Parse a boolean result string ("1" -> true, "0" -> false).
static bool expectBool(const char *s) {
    if (strcmp(s, "1") == 0) { return true; }
    demand("dispatch: non-boolean expected for a predicate arm", strcmp(s, "0") == 0);
    return false;
}

static DispatchResult predicate(bool observed, const char *resultStr) {
    DispatchResult dr;
    dr.supported = true;
    dr.observed = rv_bool(observed);
    dr.expected = rv_bool(expectBool(resultStr));
    return dr;
}

// A binary IEEE 754 boolean predicate arm (ctx-aware): expected is "1"/"0".
static DispatchResult boolResult(const RosettaCase *tc, bool observed) {
    DispatchResult dr;
    dr.supported = true;
    dr.observed = rv_bool(observed);
    dr.expected = rv_bool(strcmp(tc->resultStr, "1") == 0);
    return dr;
}

// Parse a compare-op result column to a Comparison754. dectest spells it
// "-1"/"0"/"1" or a NaN form (-> unordered); a "#"DPD result is decoded and
// classified by sign/zero/NaN.
static Comparison754 parseCmp(const char *s) {
    char t[RC_OPSTR];
    rt_trim(s, t, sizeof t);
    if (rt_hasPrefix(t, "#")) {
        D128 d = rd_decodeExpectedDec(t, SRC_DECTEST);
        if (d128_isNaN(d)) { return CMP754_UNORDERED; }
        if (d128_isZero(d)) { return CMP754_EQ; }
        return (d128_isSignMinus(d)) ? CMP754_LT : CMP754_GT;
    }
    if (strcmp(t, "-1") == 0) { return CMP754_LT; }
    if (strcmp(t, "0") == 0) { return CMP754_EQ; }
    if (strcmp(t, "1") == 0) { return CMP754_GT; }
    return CMP754_UNORDERED; // NaN spellings
}

// A String-returning arm: expected is the result string verbatim.
static DispatchResult strResult(const RosettaCase *tc, const char *observed) {
    DispatchResult dr;
    dr.supported = true;
    dr.observed = rv_str(observed);
    dr.expected = rv_str(tc->resultStr);
    return dr;
}

static DispatchResult cmpResult(const RosettaCase *tc, Comparison754 observed) {
    DispatchResult dr;
    dr.supported = true;
    dr.observed = rv_cmp(observed);
    dr.expected = rv_cmp(parseCmp(tc->resultStr));
    return dr;
}

// A D128-returning binary arm. For intel, apply the NaN-payload normalize to the
// expected value (§8); native/dectest decode the expected result string
// directly. x/y are the decoded operands the normalize needs.
static DispatchResult decBinary(const RosettaCase *tc, D128 observed, D128 x, D128 y) {
    D128 exp = rd_decodeExpectedDec(tc->resultStr, tc->source);
    if (tc->source == SRC_INTEL) {
        exp = inorm_nanBinary(x, y, exp);
    }
    DispatchResult dr;
    dr.supported = true;
    dr.observed = rv_dec(observed);
    dr.expected = rv_dec(exp);
    return dr;
}

// The addend that makes fma compute the cairo `*-` (a*b - c): -c, except that a
// NaN c propagates unchanged (CairoVectorsWorkOrder.md D-1 (a); 754-2019 §6.3
// leaves a NaN result's sign unspecified, and the corpus expects the operand's).
D128 rdisp_fmsAddend(D128 c) {
    return d128_isNaN(c) ? c : d128_negate(c);
}

// A D128-returning ternary arm (fma): intel ternary NaN-payload normalize.
static DispatchResult decTernary(const RosettaCase *tc, D128 observed, D128 x, D128 y, D128 z) {
    D128 exp = rd_decodeExpectedDec(tc->resultStr, tc->source);
    if (tc->source == SRC_INTEL) {
        exp = inorm_nanTernary(x, y, z, exp);
    }
    DispatchResult dr;
    dr.supported = true;
    dr.observed = rv_dec(observed);
    dr.expected = rv_dec(exp);
    return dr;
}

// A D128-returning min/max *Number arm: intel NaN-payload then number-cohort
// normalize on the expected value (§8).
static DispatchResult decNumber(const RosettaCase *tc, D128 observed, D128 x, D128 y, bool isMax) {
    D128 exp = rd_decodeExpectedDec(tc->resultStr, tc->source);
    if (tc->source == SRC_INTEL) {
        exp = inorm_nanBinary(x, y, exp);
        exp = inorm_number(x, y, exp, isMax);
    }
    DispatchResult dr;
    dr.supported = true;
    dr.observed = rv_dec(observed);
    dr.expected = rv_dec(exp);
    return dr;
}

// A D128-returning unary arm: expected is the decoded result string.
static DispatchResult decUnary(const RosettaCase *tc, D128 observed) {
    DispatchResult dr;
    dr.supported = true;
    dr.observed = rv_dec(observed);
    dr.expected = rv_dec(rd_decodeExpectedDec(tc->resultStr, tc->source));
    return dr;
}

// Decode operand i as a plain integer (scaleB's shift argument).
// Parse a decimal64 operand written as a 16-hex word (optionally bracketed,
// "[XXXXXXXXXXXXXXXX]") to its raw uint64 bits; strtoull stops at the ']'.
static uint64_t decode64Hex(const char *s) {
    if (s[0] == '[') { s += 1; }
    return (uint64_t)strtoull(s, NULL, 16);
}

// Clamped to int: Intel's scalbln passes n up to +-2^63, and every |n| beyond
// ~12,300 already overflows or underflows, so clamping never changes a result.
static int opInt(const RosettaCase *tc, int i) {
    long long n = strtoll(tc->operands[i], NULL, 10);
    if (n > INT_MAX) { return INT_MAX; }
    if (n < INT_MIN) { return INT_MIN; }
    return (int)n;
}

// An Int64-returning arm: expected is the parsed result string (INT64_MIN on junk).
static DispatchResult intResult(const RosettaCase *tc, int64_t observed) {
    DispatchResult dr;
    dr.supported = true;
    dr.observed = rv_int(observed);
    char *end = NULL;
    long long v = strtoll(tc->resultStr, &end, 10);
    dr.expected = rv_int((end != NULL && *end == '\0' && end != tc->resultStr) ? (int64_t)v
                                                                              : INT64_MIN);
    return dr;
}

// A UInt64-returning arm. Expected values can exceed INT64_MAX (e.g. Intel's
// 2^63 invalid sentinel), so parse with strtoull and carry the bit pattern in
// the RV_INT payload; equality is bit-exact. On an out-of-range/invalid input
// our core returns 0 while Intel returns 2^63 -- the sentinel is
// implementation-defined, so the compare's invalid allowance treats the value
// as don't-care once the 'i' flag is set.
static DispatchResult uintResult(const RosettaCase *tc, uint64_t observed) {
    DispatchResult dr;
    dr.supported = true;
    dr.observed = rv_int((int64_t)observed);
    char *end = NULL;
    unsigned long long v = strtoull(tc->resultStr, &end, 10);
    dr.expected = rv_int((end != NULL && *end == '\0' && end != tc->resultStr) ? (int64_t)v
                                                                              : INT64_MIN);
    return dr;
}

DispatchResult rdisp_run(const RosettaCase *tc, Context *ctx) {
    switch (tc->canonicalOp) {
    // Unary predicates -> Bool (quiet, no ctx). These are the arms Phase B Core
    // already provides; the rest light up as later Core phases land.
    case OP_d128_isFinite:    return predicate(d128_isFinite(op0(tc, ctx)), tc->resultStr);
    case OP_d128_isInf:       return predicate(d128_isInfinite(op0(tc, ctx)), tc->resultStr);
    case OP_d128_isNaN:       return predicate(d128_isNaN(op0(tc, ctx)), tc->resultStr);
    case OP_d128_isQNaN:      return predicate(d128_isQuietNaN(op0(tc, ctx)), tc->resultStr);
    case OP_d128_isNormal:    return predicate(d128_isNormal(op0(tc, ctx)), tc->resultStr);
    case OP_d128_isSignaling: return predicate(d128_isSignaling(op0(tc, ctx)), tc->resultStr);
    case OP_d128_isSigned:    return predicate(d128_isSignMinus(op0(tc, ctx)), tc->resultStr);
    case OP_d128_isSubnormal: return predicate(d128_isSubnormal(op0(tc, ctx)), tc->resultStr);
    case OP_d128_isZero:      return predicate(d128_isZero(op0(tc, ctx)), tc->resultStr);

    // Binary IEEE 754 compare predicates -> Bool (ctx). Phase D compare.
    case OP_d128_isEqual_ctx:
        return boolResult(tc, d128_isEqual_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isNotEqual_ctx:
        return boolResult(tc, d128_isNotEqual_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isGreater_ctx:
        return boolResult(tc, d128_isGreater_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isGreaterEqual_ctx:
        return boolResult(tc, d128_isGreaterEqual_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isGreaterUnordered_ctx:
        return boolResult(tc, d128_isGreaterUnordered_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isLess_ctx:
        return boolResult(tc, d128_isLess_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isLessEqual_ctx:
        return boolResult(tc, d128_isLessEqual_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isLessUnordered_ctx:
        return boolResult(tc, d128_isLessUnordered_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isNotGreater_ctx:
        return boolResult(tc, d128_isNotGreater_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isNotLess_ctx:
        return boolResult(tc, d128_isNotLess_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isOrdered_ctx:
        return boolResult(tc, d128_isOrdered_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isUnordered_ctx:
        return boolResult(tc, d128_isUnordered_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isGreaterSignaling_ctx:
        return boolResult(tc, d128_isGreaterSignaling_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isGreaterEqualSignaling_ctx:
        return boolResult(tc, d128_isGreaterEqualSignaling_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isGreaterUnorderedSignaling_ctx:
        return boolResult(tc, d128_isGreaterUnorderedSignaling_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isLessSignaling_ctx:
        return boolResult(tc, d128_isLessSignaling_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isLessEqualSignaling_ctx:
        return boolResult(tc, d128_isLessEqualSignaling_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isLessUnorderedSignaling_ctx:
        return boolResult(tc, d128_isLessUnorderedSignaling_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isNotGreaterSignaling_ctx:
        return boolResult(tc, d128_isNotGreaterSignaling_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_isNotLessSignaling_ctx:
        return boolResult(tc, d128_isNotLessSignaling_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));

    // D128-returning arithmetic (ctx). Phase D. Operands are decoded into
    // ordered locals (not inline args) because dectest accumulates parse flags
    // in operand order, and C leaves call-argument evaluation order unspecified.
    case OP_d128_add_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_add_ctx(x, y, ctx), x, y);
    }
    case OP_d128_subtract_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_subtract_ctx(x, y, ctx), x, y);
    }
    case OP_d128_multiply_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_multiply_ctx(x, y, ctx), x, y);
    }
    case OP_d128_divide_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_divide_ctx(x, y, ctx), x, y);
    }
    case OP_d128_fma_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        D128 z = op(tc, ctx, 2);
        return decTernary(tc, d128_fma_ctx(x, y, z, ctx), x, y, z);
    }
    case OP_d128_fms_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        D128 z = op(tc, ctx, 2);
        D128 nz = rdisp_fmsAddend(z);
        return decTernary(tc, d128_fma_ctx(x, y, nz, ctx), x, y, nz);
    }

    // Round-to-integral -> D128 (ctx). Phase D tail.
    case OP_d128_roundToIntegralSignalInexact:
        return decUnary(tc, d128_roundToIntegralSignalInexact(op0(tc, ctx), ctx));
    case OP_d128_round_integral_nearest_even:
        return decUnary(tc, d128_roundToIntegralTiesToEven_ctx(op0(tc, ctx), ctx));
    case OP_d128_round_integral_nearest_away:
        return decUnary(tc, d128_roundToIntegralTiesToAway_ctx(op0(tc, ctx), ctx));
    case OP_d128_round_integral_zero:
        return decUnary(tc, d128_roundToIntegralTowardZero_ctx(op0(tc, ctx), ctx));
    case OP_d128_round_integral_positive:
        return decUnary(tc, d128_roundToIntegralTowardPositive_ctx(op0(tc, ctx), ctx));
    case OP_d128_round_integral_negative:
        return decUnary(tc, d128_roundToIntegralTowardNegative_ctx(op0(tc, ctx), ctx));

    // divideInteger / remainder -> D128 (ctx). Phase D tail.
    case OP_d128_divideInteger_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_divideInteger_ctx(x, y, ctx), x, y);
    }
    case OP_d128_remainderTrunc_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_remainderTrunc_ctx(x, y, ctx), x, y);
    }
    case OP_d128_remainderNear_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_remainderNear_ctx(x, y, ctx), x, y);
    }

    // Transcendentals -> D128 (ctx). Phase G.
    case OP_d128_exp_ctx:
        return decUnary(tc, d128_exp_ctx(op0(tc, ctx), ctx));
    case OP_d128_exp10_ctx:
        return decUnary(tc, d128_exp10_ctx(op0(tc, ctx), ctx));
    case OP_d128_log_ctx:
        return decUnary(tc, d128_log_ctx(op0(tc, ctx), ctx));
    case OP_d128_log10_ctx:
        return decUnary(tc, d128_log10_ctx(op0(tc, ctx), ctx));
    case OP_d128_logp1_ctx:
        return decUnary(tc, d128_logp1_ctx(op0(tc, ctx), ctx));
    case OP_d128_log2p1_ctx:
        return decUnary(tc, d128_log2p1_ctx(op0(tc, ctx), ctx));
    case OP_d128_log10p1_ctx:
        return decUnary(tc, d128_log10p1_ctx(op0(tc, ctx), ctx));
    case OP_d128_expm1_ctx:
        return decUnary(tc, d128_expm1_ctx(op0(tc, ctx), ctx));
    case OP_d128_exp10m1_ctx:
        return decUnary(tc, d128_exp10m1_ctx(op0(tc, ctx), ctx));
    case OP_d128_exp2_ctx:
        return decUnary(tc, d128_exp2_ctx(op0(tc, ctx), ctx));
    case OP_d128_exp2m1_ctx:
        return decUnary(tc, d128_exp2m1_ctx(op0(tc, ctx), ctx));
    case OP_d128_log2_ctx:
        return decUnary(tc, d128_log2_ctx(op0(tc, ctx), ctx));
    case OP_d128_rSqrt_ctx:
        return decUnary(tc, d128_rSqrt_ctx(op0(tc, ctx), ctx));
    case OP_d128_hypot_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_hypot_ctx(x, y, ctx), x, y);
    }
    case OP_d128_powr_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_powr_ctx(x, y, ctx), x, y);
    }

    // logB / scaleB / quantize / quantexp / sameQuantum / ieeeClass. Phase D tail.
    case OP_d128_logB:
        return decUnary(tc, d128_logB_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_scaleB: {
        D128 x = op0(tc, ctx);
        return decUnary(tc, d128_scaleB_ctxnull(x, opInt(tc, 1), ctx));
    }
    case OP_d128_pown_ctx: {
        D128 x = op0(tc, ctx);
        return decUnary(tc, d128_pown_ctx(x, opInt(tc, 1), ctx));
    }
    case OP_d128_pow_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_pow_ctx(x, y, ctx), x, y);
    }
    case OP_d128_rootn_ctx: {
        D128 x = op0(tc, ctx);
        return decUnary(tc, d128_rootn_ctx(x, opInt(tc, 1), ctx));
    }
    case OP_d128_compound_ctx: {
        D128 x = op0(tc, ctx);
        return decUnary(tc, d128_compound_ctx(x, opInt(tc, 1), ctx));
    }
    case OP_d128_quantize: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_quantize_ctx(x, y, ctx), x, y);
    }
    case OP_d128_quantexp:
        return intResult(tc, d128_quantumInt_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_ieeeClass: {
        // Intel spells the class as its 0..9 code; dectest as a name.
        int cls = d128_ieeeClass(op0(tc, ctx));
        if (tc->source == SRC_DECTEST) { return strResult(tc, dectestClassName(cls)); }
        return intResult(tc, cls);
    }
    case OP_d128_sameQuantum: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return boolResult(tc, d128_isSameQuantum(x, y));
    }

    // sqrt / stripTrailingZeros -> D128. Phase F.
    case OP_d128_sqrt_ctx:
        return decUnary(tc, d128_sqrt_ctx(op0(tc, ctx), ctx));
    case OP_d128_stripTrailingZeros:
        return decUnary(tc, d128_stripTrailingZeros(op0(tc, ctx), 99));
    case OP_d128_nextUp:
        return decUnary(tc, d128_nextUp_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_nextDown:
        return decUnary(tc, d128_nextDown_ctxnull(op0(tc, ctx), ctx));

    // toString family -> String. Phase E.
    case OP_d128_toString: {
        char buf[64];
        d128_format(op0(tc, ctx), FORMAT_AUTO, buf);
        return strResult(tc, buf);
    }
    case OP_d128_toEngString: {
        char buf[64];
        d128_format(op0(tc, ctx), FORMAT_ENGINEERING, buf);
        return strResult(tc, buf);
    }
    case OP_d128_toExpString: {
        char buf[64];
        d128_format(op0(tc, ctx), FORMAT_EXPONENTIAL, buf);
        return strResult(tc, buf);
    }
    case OP_d128_toRawString: {
        char buf[64];
        d128_format(op0(tc, ctx), FORMAT_COEFFICIENT_QEXP, buf);
        return strResult(tc, buf);
    }
    case OP_d128_toIntelLibbidString: {
        char buf[64];
        d128_format(op0(tc, ctx), FORMAT_INTEL_LIBBID, buf);
        return strResult(tc, buf);
    }

    // totalOrder -> Bool / Comparison. Phase F.
    case OP_d128_totalOrder: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return boolResult(tc, d128_isTotallyOrdered(x, y));
    }
    case OP_d128_totalOrderMag: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return boolResult(tc, d128_isTotallyOrderedMag(x, y));
    }
    case OP_d128_compareTotal: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return intResult(tc, d128_cmpTotal(x, y));
    }
    case OP_d128_compareTotalMag: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return intResult(tc, d128_cmpTotalMag(x, y));
    }

    // min/max -> D128 (ctx). Phase F.
    case OP_d128_minimum_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_minimum_ctx(x, y, ctx), x, y);
    }
    case OP_d128_maximum_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_maximum_ctx(x, y, ctx), x, y);
    }
    case OP_d128_minimumNumber_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decNumber(tc, d128_minimumNumber_ctx(x, y, ctx), x, y, false);
    }
    case OP_d128_maximumNumber_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decNumber(tc, d128_maximumNumber_ctx(x, y, ctx), x, y, true);
    }
    case OP_d128_minimumMagnitude_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_minimumMagnitude_ctx(x, y, ctx), x, y);
    }
    case OP_d128_maximumMagnitude_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_maximumMagnitude_ctx(x, y, ctx), x, y);
    }
    case OP_d128_minimumMagnitudeNumber_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decNumber(tc, d128_minimumMagnitudeNumber_ctx(x, y, ctx), x, y, false);
    }
    case OP_d128_maximumMagnitudeNumber_ctx: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decNumber(tc, d128_maximumMagnitudeNumber_ctx(x, y, ctx), x, y, true);
    }

    // Tri-state compare -> Comparison754 (ctx). Phase D compare.
    case OP_d128_compare_ctx:
        return cmpResult(tc, cmp754Quiet_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));
    case OP_d128_compareSignaling_ctx:
        return cmpResult(tc, cmp754Signaling_ctx(op(tc, ctx, 0), op(tc, ctx, 1), ctx));

    // Non-computational sign-bit ops -> D128 (no ctx). abs/copySign are intel-
    // included; copy/negate are intel-excluded but reachable from other sources.
    case OP_d128_abs:    return decUnary(tc, d128_abs(op0(tc, ctx)));
    case OP_d128_copy:   return decUnary(tc, d128_copy(op0(tc, ctx)));
    case OP_d128_negate: return decUnary(tc, d128_negate(op0(tc, ctx)));
    case OP_d128_copySign: {
        D128 x = op(tc, ctx, 0);
        D128 y = op(tc, ctx, 1);
        return decBinary(tc, d128_copySign(x, y), x, y);
    }
    // apply_ctx: identity round-trip (the parse re-encode is the operation).
    case OP_d128_apply_ctx:
        return decUnary(tc, op0(tc, ctx));

    // decimal -> signed int64 conversions (ctx). Phase D tail; validated by the
    // intel corpus. The x-prefixed forms signal inexact.
    case OP_d128_to_int64_rnint:
        return intResult(tc, d128_toInt64TiesToEven_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_int64_rninta:
        return intResult(tc, d128_toInt64TiesToAway_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_int64_ceil:
        return intResult(tc, d128_toInt64TowardPositive_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_int64_floor:
        return intResult(tc, d128_toInt64TowardNegative_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_int64_int:
        return intResult(tc, d128_toInt64TowardZero_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_int64_xrnint:
        return intResult(tc, d128_toInt64TiesToEvenSignalInexact_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_int64_xrninta:
        return intResult(tc, d128_toInt64TiesToAwaySignalInexact_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_int64_xceil:
        return intResult(tc, d128_toInt64TowardPositiveSignalInexact_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_int64_xfloor:
        return intResult(tc, d128_toInt64TowardNegativeSignalInexact_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_int64_xint:
        return intResult(tc, d128_toInt64TowardZeroSignalInexact_ctxnull(op0(tc, ctx), ctx));

    // decimal -> unsigned int64: full directed family, mirroring int64.
    case OP_d128_to_uint64_rnint:
        return uintResult(tc, d128_toUInt64TiesToEven_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_uint64_rninta:
        return uintResult(tc, d128_toUInt64TiesToAway_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_uint64_ceil:
        return uintResult(tc, d128_toUInt64TowardPositive_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_uint64_floor:
        return uintResult(tc, d128_toUInt64TowardNegative_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_uint64_int:
        return uintResult(tc, d128_toUInt64TowardZero_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_uint64_xrnint:
        return uintResult(tc, d128_toUInt64TiesToEvenSignalInexact_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_uint64_xrninta:
        return uintResult(tc, d128_toUInt64TiesToAwaySignalInexact_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_uint64_xceil:
        return uintResult(tc, d128_toUInt64TowardPositiveSignalInexact_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_uint64_xfloor:
        return uintResult(tc, d128_toUInt64TowardNegativeSignalInexact_ctxnull(op0(tc, ctx), ctx));
    case OP_d128_to_uint64_xint:
        return uintResult(tc, d128_toUInt64TowardZeroSignalInexact_ctxnull(op0(tc, ctx), ctx));

    // Range predicates (quiet Bool) + square (unary ctx). Native-corpus only.
    case OP_d128_fitsInt64:
        return predicate(d128_fitsInt64(op0(tc, ctx)), tc->resultStr);
    case OP_d128_fitsUInt64:
        return predicate(d128_fitsUInt64(op0(tc, ctx)), tc->resultStr);
    case OP_d128_square_ctx:
        return decUnary(tc, d128_square_ctx(op0(tc, ctx), ctx));

    // decimal64 -> decimal128 widening decode (exact). The operand is a 16-hex
    // bid64/dpd64 word in brackets, parsed op-specifically (not the generic
    // decimal decode); strtoull stops at the closing ']'.
    case OP_d128_from_bid64:
        return decUnary(tc, d128_from_bid64((int64_t)decode64Hex(tc->operands[0])));
    case OP_d128_from_dpd64:
        return decUnary(tc, d128_from_dpd64((int64_t)decode64Hex(tc->operands[0])));

    // decimal character sequence -> decimal128 (strict parse). Native-only. The
    // operand is the RAW string, taken verbatim (NOT through the dialect decoder
    // -- a failure case is deliberately un-decodable). A `FAIL` result asserts
    // d128_parse rejects it: observed "did it parse" must be false (boolResult's
    // expected is `resultStr == "1"`, i.e. false for "FAIL"). Otherwise the
    // parsed value is compared bitwise against the decoded expected; on an
    // impossible failure, poison with sNaN0 (matches the Swift `?? D128_SNAN0`).
    case OP_d128_parse: {
        D128 parsed;
        bool ok = d128_parse(&parsed, tc->operands[0]);
        if (strcmp(tc->resultStr, "FAIL") == 0) { return boolResult(tc, ok); }
        return decUnary(tc, ok ? parsed : D128_SNAN0);
    }

    // Intel-only conversions (RosettaCoveragePartitionWorkOrder.md Phase 1).
    case OP_d128_fromInt64:
        return decUnary(tc, d128_fromInt64(strtoll(tc->operands[0], NULL, 10)));
    case OP_d128_fromUInt64:
        return decUnary(tc, d128_fromUInt64(strtoull(tc->operands[0], NULL, 10)));
    case OP_d128_parse_ctx: {
        // Rounding parse: rounds to 34 digits in the case's mode, raises flags.
        // A rejected string yields NaN (+ invalid).
        D128 parsed;
        bool ok = d128_parse_ctx(&parsed, tc->operands[0], ctx);
        return decUnary(tc, ok ? parsed : D128_QNAN0);
    }
    case OP_d128_roundToIntegral_ctx: {
        D128 x = op0(tc, ctx);
        switch (rr_roundFromName(tc->rounding)) {
        case ROUND_TOWARD_NEGATIVE: return decUnary(tc, d128_roundToIntegralTowardNegative_ctx(x, ctx));
        case ROUND_TOWARD_POSITIVE: return decUnary(tc, d128_roundToIntegralTowardPositive_ctx(x, ctx));
        case ROUND_TOWARD_ZERO: return decUnary(tc, d128_roundToIntegralTowardZero_ctx(x, ctx));
        case ROUND_TIES_TO_AWAY: return decUnary(tc, d128_roundToIntegralTiesToAway_ctx(x, ctx));
        case ROUND_TIES_TO_EVEN: return decUnary(tc, d128_roundToIntegralTiesToEven_ctx(x, ctx));
        default: return decUnary(tc, d128_roundToIntegralSignalInexact(x, ctx));
        }
    }
    case OP_d128_toInt64SignalInexact_ctx: {
        D128 x = op0(tc, ctx);
        switch (rr_roundFromName(tc->rounding)) {
        case ROUND_TOWARD_NEGATIVE: return intResult(tc, d128_toInt64TowardNegativeSignalInexact_ctxnull(x, ctx));
        case ROUND_TOWARD_POSITIVE: return intResult(tc, d128_toInt64TowardPositiveSignalInexact_ctxnull(x, ctx));
        case ROUND_TOWARD_ZERO: return intResult(tc, d128_toInt64TowardZeroSignalInexact_ctxnull(x, ctx));
        case ROUND_TIES_TO_AWAY: return intResult(tc, d128_toInt64TiesToAwaySignalInexact_ctxnull(x, ctx));
        case ROUND_TIES_TO_EVEN: return intResult(tc, d128_toInt64TiesToEvenSignalInexact_ctxnull(x, ctx));
        default: return intResult(tc, d128_toInt64SignalInexact_rnd_ctxnull(x, ctx->round, ctx));
        }
    }

    default: {
        DispatchResult dr;
        dr.supported = false;
        dr.observed = rv_bool(false);
        dr.expected = rv_bool(false);
        return dr;
    }
    }
}

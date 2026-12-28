// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Exercises the composite quiet predicates and the signaling predicate family
// (which raise invalidOperation on any NaN operand).

#include "wrapper_test.h"

static void test_quietComposites(void) {
    D128 two = dec("2"), three = dec("3"), nan = qnan();

    // isNotGreater == NOT(x > y): true when <= or unordered.
    CHECK(d128_isNotGreater(two, three), "notGreater 2,3");
    CHECK(!d128_isNotGreater(three, two), "notGreater 3,2");
    CHECK(d128_isNotGreater(two, nan), "notGreater 2,NaN");

    // isNotLess == NOT(x < y): mirror.
    CHECK(d128_isNotLess(three, two), "notLess 3,2");
    CHECK(!d128_isNotLess(two, three), "notLess 2,3");
    CHECK(d128_isNotLess(two, nan), "notLess 2,NaN");

    // isOrdered: true iff neither operand is NaN.
    CHECK(d128_isOrdered(two, three), "ordered 2,3");
    CHECK(!d128_isOrdered(two, nan), "ordered 2,NaN");

    // isGreaterUnordered: x > y OR unordered.
    CHECK(d128_isGreaterUnordered(three, two), "greaterUnordered 3,2");
    CHECK(!d128_isGreaterUnordered(two, three), "greaterUnordered 2,3");
    CHECK(d128_isGreaterUnordered(two, nan), "greaterUnordered 2,NaN");

    // isLessUnordered: x < y OR unordered (mirror).
    CHECK(d128_isLessUnordered(two, three), "lessUnordered 2,3");
    CHECK(!d128_isLessUnordered(three, two), "lessUnordered 3,2");
    CHECK(d128_isLessUnordered(two, nan), "lessUnordered 2,NaN");
}

static void test_signalingPredicates(void) {
    D128 two = dec("2"), three = dec("3"), twoPt0 = dec("2.0");
    Flags flags = flags_make();
    Context ctx = context_make(ROUND_TIES_TO_EVEN, &flags);

    // Boolean results agree with the ordering; no NaN, so no flag raised.
    CHECK(d128_isGreaterSignaling_ctx(three, two, &ctx), "3 > 2");
    CHECK(!d128_isGreaterSignaling_ctx(two, three, &ctx), "!(2 > 3)");
    CHECK(d128_isLessSignaling_ctx(two, three, &ctx), "2 < 3");
    CHECK(d128_isEqualSignaling_ctx(two, twoPt0, &ctx), "2 == 2.0");
    CHECK(d128_isNotEqualSignaling_ctx(two, three, &ctx), "2 != 3");
    CHECK(d128_isLessEqualSignaling_ctx(two, twoPt0, &ctx), "2 <= 2.0");
    CHECK(d128_isGreaterEqualSignaling_ctx(three, two, &ctx), "3 >= 2");
    CHECK(d128_isNotGreaterSignaling_ctx(two, three, &ctx), "notGreater 2,3");
    CHECK(d128_isNotLessSignaling_ctx(three, two, &ctx), "notLess 3,2");
    CHECK(d128_isOrderedSignaling_ctx(two, three, &ctx), "ordered 2,3");
    CHECK(!d128_isUnorderedSignaling_ctx(two, three, &ctx), "!unordered 2,3");
    CHECK(!context_isSet(&ctx, EXC754_INVALID_OPERATION), "no NaN, yet invalidOperation raised");
}

static void test_signalingRaisesOnNaN(void) {
    D128 two = dec("2"), nan = qnan();

    Flags flags = flags_make();
    Context ctx = context_make(ROUND_TIES_TO_EVEN, &flags);
    CHECK(!context_isSet(&ctx, EXC754_INVALID_OPERATION), "fresh context has invalidOperation");

    // Any NaN operand raises invalidOperation into the context.
    (void)d128_isGreaterSignaling_ctx(two, nan, &ctx);
    CHECK(context_isSet(&ctx, EXC754_INVALID_OPERATION), "greaterSignaling(2, NaN) did not signal");

    // A fresh context: unordered-signaling also signals on NaN.
    Flags flags2 = flags_make();
    Context ctx2 = context_make(ROUND_TIES_TO_EVEN, &flags2);
    (void)d128_isUnorderedSignaling_ctx(two, nan, &ctx2);
    CHECK(context_isSet(&ctx2, EXC754_INVALID_OPERATION), "unorderedSignaling(2, NaN) did not signal");
}

int main(void) {
    test_quietComposites();
    test_signalingPredicates();
    test_signalingRaisesOnNaN();
    return finish("test_compare_family");
}

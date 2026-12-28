// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Exercises the public quiet comparison predicates (the named IEEE forms).

#include "wrapper_test.h"

static void test_namedQuietPredicates(void) {
    D128 two = dec("2"), three = dec("3"), twoPt0 = dec("2.0");

    CHECK(d128_isEqual(two, twoPt0), "2 == 2.0");
    CHECK(d128_isNotEqual(two, three), "2 != 3");
    CHECK(!d128_isNotEqual(two, twoPt0), "!(2 != 2.0)");

    CHECK(d128_isLess(two, three), "2 < 3");
    CHECK(d128_isLessEqual(two, twoPt0), "2 <= 2.0");

    CHECK(d128_isGreater(three, two), "3 > 2");
    CHECK(!d128_isGreater(two, three), "!(2 > 3)");
    CHECK(!d128_isGreater(two, twoPt0), "!(2 > 2.0)");

    CHECK(d128_isGreaterEqual(three, two), "3 >= 2");
    CHECK(d128_isGreaterEqual(two, twoPt0), "2 >= 2.0");
    CHECK(!d128_isGreaterEqual(two, three), "!(2 >= 3)");
}

static void test_nanIsUnordered(void) {
    D128 two = dec("2"), nan = qnan();

    // NaN is unordered: not-equal is true; ordering predicates are false.
    CHECK(d128_isNotEqual(two, nan), "2 != NaN");
    CHECK(!d128_isGreater(two, nan), "!(2 > NaN)");
    CHECK(!d128_isGreaterEqual(two, nan), "!(2 >= NaN)");
    CHECK(!d128_isGreater(nan, two), "!(NaN > 2)");
    CHECK(d128_isUnordered(two, nan), "2 unordered NaN");
}

int main(void) {
    test_namedQuietPredicates();
    test_nanIsUnordered();
    return finish("test_quiet_comparison");
}

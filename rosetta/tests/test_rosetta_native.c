// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Rosetta — proof that the native dialect runs through the same dispatch +
// reconcile core as the three corpora: a handful of arithmetic and predicate
// lines, through the single-line and inline-bulk paths.

#include <stdio.h>
#include <string.h>

#include "RosettaCase.h"
#include "RosettaNative.h"
#include "RosettaRunner.h"

static int failures = 0;

// Native lines given inline, through the core dispatch: every line must pass.
static void nativeLines(const char *const *lines, int n) {
    static RosettaCase cases[32];
    for (int i = 0; i < n; i++) {
        if (!np_parseLine(lines[i], &cases[i])) {
            failures++;
            fprintf(stderr, "FAIL not a native line: %s\n", lines[i]);
            return;
        }
    }
    RosettaOutcome out = rrun_run(cases, n);
    if (out.failed != 0 || out.passed != n) {
        failures++;
        fprintf(stderr, "FAIL native lines: %d passed, %d failed, %d skipped\n", out.passed, out.failed, out.skipped);
    }
}

#define NATIVE_LINES(...)                                    \
    do {                                                     \
        const char *const ls[] = {__VA_ARGS__};              \
        nativeLines(ls, (int)(sizeof ls / sizeof ls[0]));    \
    } while (0)

// Single-case path — one line, full verdict on failure.
static void test_assertOneArithmetic(void) {
    NATIVE_LINES("d128_add_ctx TIES_TO_EVEN 1.5 2.5 -> 4.0");
    NATIVE_LINES("d128_divide_ctx TIES_TO_EVEN 1 3 -> 0.3333333333333333333333333333333333 x");
}

static void test_assertOnePredicate(void) { NATIVE_LINES("d128_isLess_ctx TIES_TO_EVEN -Inf 0 -> 1"); }

// Inline-bulk path — arithmetic across all four rounding-relevant ops.
static void test_inlineArithmetic(void) {
    NATIVE_LINES("d128_add_ctx TIES_TO_EVEN 1 2 -> 3",
                 "d128_subtract_ctx TIES_TO_EVEN 5 2 -> 3",
                 "d128_multiply_ctx TIES_TO_EVEN 1.5 2 -> 3.0",
                 "d128_divide_ctx TIES_TO_EVEN 1 4 -> 0.25",
                 "d128_fma_ctx TIES_TO_EVEN 2 3 4 -> 10",
                 "d128_sqrt_ctx TIES_TO_EVEN 4 -> 2");
}

// Inline-bulk path — predicates and compares return Bool/Comparison754/Int.
static void test_inlinePredicates(void) {
    NATIVE_LINES("d128_isNaN TIES_TO_EVEN NaN -> 1",
                 "d128_isNaN TIES_TO_EVEN 1 -> 0",
                 "d128_isInf TIES_TO_EVEN Inf -> 1",
                 "d128_isZero TIES_TO_EVEN 0 -> 1",
                 "d128_isSigned TIES_TO_EVEN -1 -> 1",
                 "d128_isLess_ctx TIES_TO_EVEN 1 2 -> 1",
                 "d128_isGreater_ctx TIES_TO_EVEN 1 2 -> 0",
                 "d128_isEqual_ctx TIES_TO_EVEN 1.0 1 -> 1",
                 "d128_compare_ctx TIES_TO_EVEN 1 2 -> -1",
                 "d128_compare_ctx TIES_TO_EVEN 2 2 -> 0",
                 "d128_compareTotal TIES_TO_EVEN 1 2 -> -1");
}

int main(void) {
    test_assertOneArithmetic();
    test_assertOnePredicate();
    test_inlineArithmetic();
    test_inlinePredicates();
    if (failures != 0) {
        fprintf(stderr, "test_rosetta_native: %d failures\n", failures);
        return 1;
    }
    printf("test_rosetta_native: OK\n");
    return 0;
}

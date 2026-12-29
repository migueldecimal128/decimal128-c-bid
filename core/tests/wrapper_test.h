// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_WRAPPER_TEST_H
#define DECIMAL128C_WRAPPER_TEST_H

// Harness for the wrapper-level tests: like core_test.h, but through the public
// umbrella header only (decimal128.h) -- C's wrapper layer is that header, so
// these are the API a real consumer sees.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "decimal128.h"

static int failures = 0;

#define CHECK(cond, ...)                                          \
    do {                                                          \
        if (!(cond)) {                                            \
            failures++;                                           \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);  \
            fprintf(stderr, __VA_ARGS__);                         \
            fprintf(stderr, "\n");                                \
        }                                                         \
    } while (0)

// A decimal literal the test knows is valid.
static inline D128 dec(const char *s) {
    D128 d;
    bool ok = d128_parse(&d, s);
    CHECK(ok, "bad literal '%s'", s);
    return d;
}

static inline D128 num(int64_t n) { return d128_fromInt64(n); }
static inline D128 qnan(void) { return d128_nan_64x64(false, false, 0, 0); }
static inline D128 snan(void) { return d128_nan_64x64(false, true, 0, 0); }

// IEEE equality (comparePartial == EQ): +0 == -0, NaN != NaN.
static inline bool eq(D128 a, D128 b) { return d128_cmp754Quiet(a, b) == CMP754_EQ; }

// Render x in a style into a rotating static buffer.
static inline const char *str(D128 x, int style) {
    static char buf[4][128];
    static int slot = 0;
    char *b = buf[slot++ & 3];
    d128_format(b, x, style);
    return b;
}

static inline bool hasSuffix(const char *s, const char *suffix) {
    size_t n = strlen(s), m = strlen(suffix);
    return n >= m && strcmp(s + n - m, suffix) == 0;
}

static inline int finish(const char *name) {
    if (failures != 0) {
        fprintf(stderr, "%s: %d failures\n", name, failures);
        return 1;
    }
    printf("%s: OK\n", name);
    return 0;
}

#endif

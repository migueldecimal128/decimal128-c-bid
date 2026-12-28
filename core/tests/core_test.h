// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_TEST_H
#define DECIMAL128C_CORE_TEST_H

// Minimal harness for the core tests: a per-file failure count, CHECK (report
// and continue), and the parse / format helpers the tests share. Each test is a
// named `static void test_<name>(void)` called from main; main returns
// `failures != 0` (CTest keys on the exit code).

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "D128.h"
#include "D128Parse.h"
#include "D128Print.h"

static int failures = 0;

#ifndef CHECK
#define CHECK(cond, ...)                                          \
    do {                                                          \
        if (!(cond)) {                                            \
            failures++;                                           \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);  \
            fprintf(stderr, __VA_ARGS__);                         \
            fprintf(stderr, "\n");                                \
        }                                                         \
    } while (0)
#endif

// Parse a decimal literal the test knows is valid.
static inline D128 dec(const char *s) {
    D128 d;
    bool ok = d128_parse(s, &d);
    CHECK(ok, "bad literal '%s'", s);
    return d;
}

// Render x in a style into a rotating static buffer.
static inline const char *fmt(D128 x, int style) {
    static char buf[4][128];
    static int slot = 0;
    char *b = buf[slot++ & 3];
    d128_format(x, style, b);
    return b;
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

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RosettaCase.h"
#include "RosettaDectest.h"
#include "RosettaShared.h"

// What this port checks about the shared run set (RosettaHarnessAlignmentWorkOrder.md
// R-2). The partition itself (every corpus token in exactly one of include /
// exclude, no stale keys, every skip matching a case, file lists matching the
// corpus directories) is checked once, in resources/rosetta/check_rosetta.py.
// Here:
//   - the shared data loads, and every include value names a CanonicalOp (the
//     runner fails any included op that has no dispatch arm, R-7);
//   - the dectest parser's own `rounding` and `null-operand` rules equal
//     dectest.map's (`precision` it reads from the data).

static int failures = 0;

static void check(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "test_rosetta_coverage: FAIL: %s\n", what);
        failures += 1;
    }
}

// True iff the parser runs cases under the given dectest rounding directive.
static int parserRuns(const char *mode) {
    DectestEnv env;
    dt_resetEnv(&env);
    RosettaCase c;
    char directive[64];
    snprintf(directive, sizeof directive, "rounding: %s", mode);
    dt_parseLine(&env, directive, &c);
    return dt_parseLine(&env, "t1 add 1 1 -> 2", &c);
}

// True iff name is one of the comma-separated entries of list.
static int listed(const char *list, const char *name) {
    size_t n = strlen(name);
    const char *p = list;
    while (*p != '\0') {
        const char *comma = strchr(p, ',');
        size_t len = (comma == NULL) ? strlen(p) : (size_t)(comma - p);
        if (len == n && strncmp(p, name, n) == 0) { return 1; }
        if (comma == NULL) { break; }
        p = comma + 1;
    }
    return 0;
}

// files.index, the maps, the skips, runner.exclude and expected.tsv load, and
// every include value names a CanonicalOp.
static void test_sharedDataLoads(void) {
    int i = 0;
    while (i < rshared_errorCount()) {
        fprintf(stderr, "test_rosetta_coverage: shared data: %s\n", rshared_error(i));
        failures += 1;
        i += 1;
    }
    static const char *const sources[] = {"dectest", "fptest", "intel", "cairo"};
    i = 0;
    while (i < 4) {
        char msg[96];
        snprintf(msg, sizeof msg, "files.index lists no %s files", sources[i]);
        check(rshared_fileCount(sources[i]) > 0, msg);
        snprintf(msg, sizeof msg, "%s.map includes nothing", sources[i]);
        check(rshared_includeCount(sources[i]) > 0, msg);
        i += 1;
    }
}

// The dectest parser applies dectest.map's `rounding` and `null-operand` scope
// rules itself; they must be exactly the data's (`precision` it reads from the
// data).
static void test_dectestScopeMatchesParser(void) {
    int i = 0;
    const char *precision = rshared_scope("dectest", "precision");
    check(precision != NULL && strcmp(precision, "34") == 0, "dectest.map precision is not 34");

    // Every GDAS rounding name: the parser runs exactly those dectest.map lists.
    const char *rounding = rshared_scope("dectest", "rounding");
    check(rounding != NULL, "dectest.map has no rounding scope rule");
    static const char *const gdas[] = {"ceiling", "down", "floor", "half_down", "half_even", "half_up", "up", "05up"};
    i = 0;
    while (rounding != NULL && i < 8) {
        char msg[96];
        snprintf(msg, sizeof msg, "dectest rounding '%s': dectest.map and the parser disagree", gdas[i]);
        check(listed(rounding, gdas[i]) == parserRuns(gdas[i]), msg);
        i += 1;
    }

    // The parser drops a case with a bare `#` operand.
    const char *nullOperand = rshared_scope("dectest", "null-operand");
    check(nullOperand != NULL && strcmp(nullOperand, "#") == 0, "dectest.map null-operand is not '#'");
    DectestEnv env;
    dt_resetEnv(&env);
    RosettaCase c;
    check(!dt_parseLine(&env, "t1 add # 1 -> NaN", &c), "the parser no longer drops a bare '#' operand");
}

int main(void) {
    test_sharedDataLoads();
    test_dectestScopeMatchesParser();
    if (failures != 0) { return 1; }
    printf("test_rosetta_coverage: OK\n");
    return 0;
}

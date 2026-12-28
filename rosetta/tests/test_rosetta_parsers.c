// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Rosetta — parser smoke tests: each source parses its real corpus into
// canonical cases, every included operator is actually reached, every produced
// op is an included one (no stray keys), and operands/result survive.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RosettaCanonicalOp.h"
#include "RosettaCase.h"
#include "RosettaDectest.h"
#include "RosettaFptest.h"
#include "RosettaIntel.h"
#include "RosettaShared.h"

#ifndef ROSETTA_DATA_DIR
#define ROSETTA_DATA_DIR "."
#endif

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

// Parse every line of one corpus file, marking each produced op in seen[].
static int parseFile(const char *source, const char *file, bool *seen) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s/%s", ROSETTA_DATA_DIR, source, file);
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        CHECK(false, "cannot open %s", path);
        return 0;
    }
    DectestEnv env;
    dt_resetEnv(&env);
    char line[2048];
    int n = 0;
    static RosettaCase c;
    while (fgets(line, sizeof line, f) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) { line[--len] = '\0'; }
        bool got;
        if (strcmp(source, "dectest") == 0) {
            got = dt_parseLine(&env, line, &c);
        } else if (strcmp(source, "fptest") == 0) {
            got = fp_parseLine(line, &c);
        } else {
            got = ic_parseLine(line, &c);
        }
        if (!got) { continue; }
        n += 1;
        CHECK(c.numOperands > 0, "empty operands: %s", c.text);
        CHECK(c.resultStr[0] != '\0', "empty result: %s", c.text);
        CHECK(c.rounding[0] != '\0', "empty rounding: %s", c.text);
        CHECK(c.canonicalOp >= 0 && c.canonicalOp < OP_COUNT, "bad canonical op: %s", c.text);
        if (c.canonicalOp >= 0 && c.canonicalOp < OP_COUNT) { seen[c.canonicalOp] = true; }
    }
    fclose(f);
    return n;
}

// Shared assertions for a source's emitted cases against its include map.
static void check(const char *source, const char *const *files, int nfiles) {
    bool seen[OP_COUNT];
    memset(seen, 0, sizeof seen);
    int n = 0;
    for (int i = 0; i < nfiles; i++) { n += parseFile(source, files[i], seen); }
    CHECK(n > 0, "%s produced no Rosetta cases", source);
    bool included[OP_COUNT];
    memset(included, 0, sizeof included);
    for (int i = 0; i < rshared_includeCount(source); i++) {
        int op = rshared_includeValue(source, i);
        if (op >= 0 && op < OP_COUNT) { included[op] = true; }
    }
    // No stray ops, and every included operator is reached by the corpus.
    for (int op = 0; op < OP_COUNT; op++) {
        CHECK(!seen[op] || included[op], "%s: canonical op %s not in include map", source, op_name(op));
        CHECK(!included[op] || seen[op], "%s: included operator %s produced no cases", source, op_name(op));
    }
}

static void checkSource(const char *source) {
    int nfiles = rshared_fileCount(source);
    const char **files = malloc((size_t)(nfiles > 0 ? nfiles : 1) * sizeof *files);
    if (files == NULL) { fprintf(stderr, "test_rosetta_parsers: out of memory\n"); exit(2); }
    for (int i = 0; i < nfiles; i++) { files[i] = rshared_file(source, i); }
    check(source, files, nfiles);
    free(files);
}

static void test_fptestParserEmitsCanonicalCases(void) { checkSource("fptest"); }

static void test_intelParserEmitsCanonicalCases(void) {
    const char *files[] = {"readtest.in"};
    check("intel", files, 1);
}

static void test_dectestParserEmitsCanonicalCases(void) { checkSource("dectest"); }

int main(void) {
    test_fptestParserEmitsCanonicalCases();
    test_intelParserEmitsCanonicalCases();
    test_dectestParserEmitsCanonicalCases();
    if (failures != 0) {
        fprintf(stderr, "test_rosetta_parsers: %d failures\n", failures);
        return 1;
    }
    printf("test_rosetta_parsers: OK\n");
    return 0;
}

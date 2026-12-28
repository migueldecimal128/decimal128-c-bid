// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h> // strtoul
#include <string.h>

#include "Context.h"
#include "D128.h"
#include "D128Exp.h"
#include "D128Log.h"
#include "D128CodecBid.h"
#include "Flags.h"
#include "Round.h"
#include "RosettaDialect.h" // rd_parseBidHex

// Phase G: exp / exp10 / ln / log10 validated BIT-EXACT against the Kotlin
// golden vectors (golden/kotlin_logexp.txt, Intel readtest.in format with
// Kotlin's own RESULT/FLAGS). This is the gold-standard transcendental oracle.

#ifndef GOLDEN_DIR
#define GOLDEN_DIR "."
#endif

static int failures = 0;

// Golden lines whose Kotlin result is wrong, with the correct BID result (as
// Swift's TestGoldenLogExp.kotlinErrors). exp of a tiny positive x under
// round-toward-positive: e^x > 1, so the result is the next decimal128 above 1
// (1.000...001, coefficient 10^33 + 1), not 1. Kotlin's 38-digit exp rounded
// 1 + x to exactly 1; C's exp is correctly rounded in every rounding direction
// and gives the next decimal128 above 1.
typedef struct {
    const char *op;
    const char *rnd;
    const char *opnd;
    const char *res;
    const char *correct;
} KotlinError;

static const KotlinError KOTLIN_ERRORS[] = {
    {"bid128_exp", "2", "[00000000000000000000000000000001]", "[2ffe314dc6448d9338c15b0a00000000]", "[2ffe314dc6448d9338c15b0a00000001]"},
    {"bid128_exp", "2", "[00000000000000000000000000000003]", "[2ffe314dc6448d9338c15b0a00000000]", "[2ffe314dc6448d9338c15b0a00000001]"},
    {"bid128_exp", "2", "[0000106f4216d9dbbd95c90355555555]", "[2ffe314dc6448d9338c15b0a00000000]", "[2ffe314dc6448d9338c15b0a00000001]"},
    {"bid128_exp", "2", "[00420000000000000000000000000001]", "[2ffe314dc6448d9338c15b0a00000000]", "[2ffe314dc6448d9338c15b0a00000001]"},
    {"bid128_exp", "2", "[00420000000000000000000000000003]", "[2ffe314dc6448d9338c15b0a00000000]", "[2ffe314dc6448d9338c15b0a00000001]"},
};

// The corrected result for a listed golden line, or NULL.
static const char *kotlinCorrection(const char *op, const char *rnd, const char *opnd, const char *res) {
    for (size_t i = 0; i < sizeof KOTLIN_ERRORS / sizeof KOTLIN_ERRORS[0]; i++) {
        const KotlinError *e = &KOTLIN_ERRORS[i];
        if ((strcmp(op, e->op) == 0) && (strcmp(rnd, e->rnd) == 0) && (strcmp(opnd, e->opnd) == 0) &&
            (strcmp(res, e->res) == 0)) {
            return e->correct;
        }
    }
    return NULL;
}

// Map the live ctx flags to the Intel flag byte (ignoring 0x02 unnormal).
static unsigned intelFlags(const Flags *f) {
    unsigned b = 0;
    if (flags_isSet(f, EXC754_INVALID_OPERATION)) { b |= 0x01; }
    if (flags_isSet(f, EXC754_DIVISION_BY_ZERO)) { b |= 0x04; }
    if (flags_isSet(f, EXC754_OVERFLOW)) { b |= 0x08; }
    if (flags_isSet(f, EXC754_UNDERFLOW)) { b |= 0x10; }
    if (flags_isSet(f, EXC754_INEXACT)) { b |= 0x20; }
    return b;
}

// Runs every golden line for one op; returns the number of cases.
static int runGolden(const char *wantOp) {
    char path[1024];
    snprintf(path, sizeof path, "%s/kotlin_logexp.txt", GOLDEN_DIR);
    FILE *fp = fopen(path, "r");
    if (fp == NULL) {
        fprintf(stderr, "cannot open %s\n", path);
        failures++;
        return 0;
    }

    char line[512];
    int total = 0, exp = 0, exp10 = 0, ln = 0, log10 = 0;
    while (fgets(line, sizeof line, fp) != NULL) {
        if (line[0] == '-' || line[0] == '\n' || line[0] == '#') { continue; }
        char op[32], rndStr[8], opnd[64], res[64], flagStr[16];
        int got = sscanf(line, "%31s %7s %63s %63s %15s", op, rndStr, opnd, res, flagStr);
        if (got < 5) { continue; }
        if (strcmp(op, wantOp) != 0) { continue; }

        const char *correct = kotlinCorrection(op, rndStr, opnd, res);
        U128 obid, ebid;
        if (!rd_parseBidHex(opnd, &obid) || !rd_parseBidHex((correct != NULL) ? correct : res, &ebid)) {
            fprintf(stderr, "FAIL parse hex: %s", line);
            failures++;
            continue;
        }
        D128 x = d128_from_bid128(obid);
        D128 expected = d128_from_bid128(ebid);
        unsigned expFlags = (unsigned)strtoul(flagStr, NULL, 16) & ~0x02u;

        // Intel rounding code: 0/1/2/3/4 -> ties-even / toward-neg / toward-pos
        // / toward-zero / ties-away.
        Round rnd = ROUND_TIES_TO_EVEN;
        switch (rndStr[0]) {
        case '1': rnd = ROUND_TOWARD_NEGATIVE; break;
        case '2': rnd = ROUND_TOWARD_POSITIVE; break;
        case '3': rnd = ROUND_TOWARD_ZERO; break;
        case '4': rnd = ROUND_TIES_TO_AWAY; break;
        default: break;
        }
        Flags fl = flags_make();
        Context ctx = context_make(rnd, &fl);
        D128 observed;
        if (strcmp(op, "bid128_exp") == 0) {
            observed = d128_exp_ctx(x, &ctx); exp++;
        } else if (strcmp(op, "bid128_exp10") == 0) {
            observed = d128_exp10_ctx(x, &ctx); exp10++;
        } else if (strcmp(op, "bid128_log") == 0) {
            observed = d128_log_ctx(x, &ctx); ln++;
        } else if (strcmp(op, "bid128_log10") == 0) {
            observed = d128_log10_ctx(x, &ctx); log10++;
        } else {
            continue;
        }
        total++;

        bool valueOK = d128_bitwiseEQ(observed, expected);
        unsigned obsFlags = intelFlags(&fl);
        bool flagsOK = obsFlags == expFlags;
        if (!valueOK || !flagsOK) {
            failures++;
            if (failures <= 30) {
                fprintf(stderr, "FAIL %s: obs %llx:%llx exp %llx:%llx | flags obs %02x exp %02x\n  %s",
                        op, (unsigned long long)d128_rawHi64(observed), (unsigned long long)d128_rawLo64(observed),
                        (unsigned long long)d128_rawHi64(expected), (unsigned long long)d128_rawLo64(expected),
                        obsFlags, expFlags, line);
            }
        }
    }
    fclose(fp);

    printf("golden_logexp %s: %d vectors (exp=%d exp10=%d ln=%d log10=%d)\n", wantOp, total, exp, exp10, ln, log10);
    if (total == 0) {
        failures++;
        fprintf(stderr, "FAIL no golden cases for %s\n", wantOp);
    }
    return total;
}

static void test_testLn(void) { runGolden("bid128_log"); }
static void test_testLog10(void) { runGolden("bid128_log10"); }
static void test_testExp(void) { runGolden("bid128_exp"); }
static void test_testExp10(void) { runGolden("bid128_exp10"); }

int main(void) {
    test_testLn();
    test_testLog10();
    test_testExp();
    test_testExp10();
    if (failures == 0) {
        printf("golden_logexp: all bit-exact\n");
        return 0;
    }
    fprintf(stderr, "golden_logexp: %d failure(s)\n", failures);
    return 1;
}

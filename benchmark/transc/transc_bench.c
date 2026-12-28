// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Transcendental microbenchmark (D48CWorkOrder.md C-7): exp, exp10, ln, log10,
// pow, pown n > 0, pown n < 0, compound (CompoundD48OnePlusXWorkOrder.md) and
// lnp1 / log2p1 / log10p1 / expm1 / exp10m1 (LogP1ExpM1WorkOrder.md), each
// over its 64-input pool from the shared
// decimal128-resources/d48/bench_pool.txt, ties-to-even (the flag-free `_tte`
// rung). Same pools and method as Swift Decimal128Transc and zig
// bench/transcendental.zig, so the ns/op line up across ports: each rep cycles
// the whole pool, the rep count is calibrated to ~30 ms, and the result is the
// minimum of 7 reps.
//
// The op-benchmark suite doesn't cover exp/ln/pow, so this is where their cost is
// measured. Build and run: see README.md here.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include "decimal128.h"

#if defined(_WIN32)
#include <windows.h>
static double now_ns(void) {
    LARGE_INTEGER freq, ctr;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&ctr);
    return (double)ctr.QuadPart * 1e9 / (double)freq.QuadPart;
}
#else
static double now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
#endif

enum { REPS = 7, POOL_SIZE = 64, LINE_MAX_LEN = 256 };

typedef enum { OP_EXP, OP_EXP10, OP_LN, OP_LOG10, OP_POW, OP_POWN_POS, OP_POWN_NEG, OP_COMPOUND,
               OP_LNP1, OP_LOG2P1, OP_LOG10P1, OP_EXPM1, OP_EXP10M1, OP_COUNT } Op;
static const char *const OP_NAMES[OP_COUNT] = {
    "exp", "exp10", "log", "log10", "pow", "pown_pos", "pown_neg", "compound",
    "logp1", "log2p1", "log10p1", "expm1", "exp10m1"
};

typedef struct {
    D128 x;
    D128 y;
    int n;
} Arg;

static Arg pools[OP_COUNT][POOL_SIZE];

// The pool pointer is read through a volatile, and every result is folded into
// a volatile sink, so the compiler can neither hoist the inputs nor drop a call.
static const Arg *volatile g_pool;
static volatile int64_t g_sink;

static void fail(const char *msg, const char *line) {
    fprintf(stderr, "transc_bench: %s: %s\n", msg, line);
    exit(1);
}

static void loadPools(const char *path) {
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        fprintf(stderr, "transc_bench: cannot read %s (run `git submodule update --init`)\n", path);
        exit(1);
    }
    int counts[OP_COUNT] = {0};
    char line[LINE_MAX_LEN];
    while (fgets(line, sizeof line, f) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if ((line[0] == '#') || (line[0] == '\0')) { continue; }
        char copy[LINE_MAX_LEN];
        memcpy(copy, line, sizeof copy);
        char *opName = strtok(copy, " ");
        char *a = strtok(NULL, " ");
        char *b = strtok(NULL, " ");
        int op = 0;
        while ((op < OP_COUNT) && (strcmp(opName, OP_NAMES[op]) != 0)) { op += 1; }
        // A pool for an op this bench doesn't run is skipped, as in every port: the
        // shared pool file can grow without breaking a port pinned to older resources.
        if (op == OP_COUNT) { continue; }
        if (counts[op] == POOL_SIZE) { fail("too many inputs", line); }
        Arg *arg = &pools[op][counts[op]];
        if ((a == NULL) || (!d128_parse(a, &arg->x))) { fail("bad operand", line); }
        arg->y = arg->x;
        arg->n = 0;
        if (b != NULL) {
            if (op == OP_POW) {
                if (!d128_parse(b, &arg->y)) { fail("bad operand", line); }
            } else {
                char *end = NULL;
                long v = strtol(b, &end, 10);
                if ((*end != '\0') || (v < -2147483647L - 1) || (v > 2147483647L)) { fail("bad n", line); }
                arg->n = (int)v;
            }
        }
        counts[op] += 1;
    }
    fclose(f);
    for (int op = 0; op < OP_COUNT; op += 1) {
        if (counts[op] != POOL_SIZE) {
            fprintf(stderr, "transc_bench: %s: %d inputs, want %d\n", OP_NAMES[op], counts[op], POOL_SIZE);
            exit(1);
        }
    }
}

static inline D128 apply(Op op, const Arg *a) {
    switch (op) {
    case OP_EXP: return d128_exp_tte(a->x);
    case OP_EXP10: return d128_exp10_tte(a->x);
    case OP_LN: return d128_log_tte(a->x);
    case OP_LOG10: return d128_log10_tte(a->x);
    case OP_POW: return d128_pow_tte(a->x, a->y);
    case OP_COMPOUND: return d128_compound_tte(a->x, a->n);
    case OP_LNP1: return d128_logp1_tte(a->x);
    case OP_LOG2P1: return d128_log2p1_tte(a->x);
    case OP_LOG10P1: return d128_log10p1_tte(a->x);
    case OP_EXPM1: return d128_expm1_tte(a->x);
    case OP_EXP10M1: return d128_exp10m1_tte(a->x);
    default: return d128_pown_tte(a->x, a->n);
    }
}

// Wall time of `passes` cycles over the whole pool, in ns.
static double pass(Op op, long passes) {
    const Arg *p = g_pool;
    int64_t acc = 0;
    double start = now_ns();
    for (long i = 0; i < passes; i += 1) {
        for (int j = 0; j < POOL_SIZE; j += 1) {
            D128 r = apply(op, &p[j]);
            acc ^= d128_rawLo64(r) ^ d128_rawHi64(r);
        }
    }
    double elapsed = now_ns() - start;
    g_sink = acc;
    return elapsed;
}

static double nsPerOp(Op op) {
    g_pool = pools[op];
    long passes = 1;
    while (pass(op, passes) < 2e6) { passes *= 2; }
    double perPass = pass(op, passes) / (double)passes;
    long target = (long)(30e6 / perPass);
    if (target < 1) { target = 1; }
    double best = 1e300;
    for (int r = 0; r < REPS; r += 1) {
        double ns = pass(op, target) / (double)(target * POOL_SIZE);
        if (ns < best) { best = ns; }
    }
    return best;
}

int main(void) {
    loadPools(TRANSC_RESOURCES_DIR "/d48/bench_pool.txt");
    printf("op           ns/op\n");
    for (int op = 0; op < OP_COUNT; op += 1) {
        printf("%-9s%10.1f\n", OP_NAMES[op], nsPerOp((Op)op));
    }
    return 0;
}

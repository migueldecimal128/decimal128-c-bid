// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Full FIXED-OPERAND microbenchmark for the decimal128-c core — the cross-port
// `thru*` arm.
//
// This is the C counterpart to the value-type ports' fixed-operand harnesses
// (Swift Decimal128Bench, Rust benches/compare.rs, Zig bench/main.zig): the SAME
// fixed representative operand per band, best-case / branch-predicted, so the
// ns/op slot directly into the cross-port tables in www/BenchmarkResults.md.
// It is DELIBERATELY NOT the swept Google-Benchmark bench_main.cpp — that arm is
// P-gen swept (Time/4096 over a generated input distribution) with the in-process
// libbid / decQuad / mpdecimal peers, an average-case measurement answering a
// different question. This arm is d128-only (the peer ratios live in the swept
// bench); its job is the isolated fast-path cost, mutually comparable across ports.
//
// Methodology (identical to Swift/Rust/Zig): parse operands once outside the loop;
// calibrate an iteration count, then adaptively grow to ~30 ms/measurement; report
// the MINIMUM over 7 reps; a compiler black-box on one operand each iteration
// defeats folding/LICM; clock via clock_gettime(CLOCK_MONOTONIC). Ops map to the
// flag-free `_tte` rung (the public add/subtract/multiply/divide/fma).
//
// Bands (BenchmarkMatrix.md §3): add/sub SQ·NQ·OQ·FQ, mul 34 (XP), div 34 (XD) +
// CD/PT/PT1, fma gen/wide/near. Rows printed as "%-9s %7.2f".
//
// Build (run Rcf, arm64) — compile the bench WITH the core+primitive sources under
// ThinLTO so the kernels inline (parity with Zig's compile-from-source and with the
// swept bench's CMAKE_INTERPROCEDURAL_OPTIMIZATION):
//   cc -O3 -march=native -std=c11 -fwrapv -flto=thin -DVERIFY_ENABLED=0 \
//     -Icore/include -Iprimitive/include \
//     benchmark/cd128_fixed_bench.c core/src/*.c primitive/src/*.c -lm -o cd128_fixed_bench
//   ./cd128_fixed_bench
//
// DO NOT link a plain (non-LTO) static core archive: without cross-TU inlining the
// wide-kernel bands are inflated by a packaging tax that the value-type ports don't
// pay (measured: mul 34 48.6 vs 40.5, sub FQ 16.1 vs 6.1) — the same module-boundary
// effect Swift's CMO fixed (run Rsw2). Full `-flto` miscompiles on AppleClang 21
// (clang-2100) — use ThinLTO (`-flto=thin`), never plain `-flto`.

#include <stdio.h>
#include <stdint.h>
#include <time.h>

#include "decimal128.h"

// ---- timing -----------------------------------------------------------------

static inline double now_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

// Compiler black-box: force the value to be reloaded so the optimizer cannot
// hoist the op out of the loop or fold across iterations.
static inline D128 blackbox(D128 v) {
    __asm__ volatile("" : "+r"(d128_rawLo64(v)), "+r"(d128_rawHi64(v)));
    return v;
}

// Volatile sink so the whole computation is observed (no DCE).
static volatile int64_t g_sink;
static inline void consume(D128 v) { g_sink ^= d128_rawLo64(v) ^ d128_rawHi64(v); }

typedef D128 (*binop)(D128, D128);

static double measure_binop(binop op, D128 a, D128 b, uint64_t iters) {
    double t0 = now_seconds();
    for (uint64_t i = 0; i < iters; i++) {
        D128 av = blackbox(a);
        consume(op(av, b));
    }
    return now_seconds() - t0;
}

static double measure_fma(D128 lhs, D128 rhs, D128 self, uint64_t iters) {
    double t0 = now_seconds();
    for (uint64_t i = 0; i < iters; i++) {
        D128 s = blackbox(self);
        consume(d128_fma_tte(lhs, rhs, s));
    }
    return now_seconds() - t0;
}

// Calibrate to ~30 ms/measurement, min over 7 reps, return ns/op.
#define CALIBRATE(measure_call)                                           \
    do {                                                                  \
        const double target = 0.030;                                      \
        uint64_t iters = 1000;                                            \
        for (;;) {                                                        \
            double dt = (measure_call);                                   \
            if (dt >= target) {                                           \
                double scale = target / (dt > 0 ? dt : 1e-9);             \
                uint64_t next = (uint64_t)((double)iters * scale);        \
                iters = (next > iters) ? next : iters;                    \
                break;                                                    \
            }                                                             \
            iters *= 4;                                                   \
        }                                                                 \
        double best = 1e300;                                             \
        for (int r = 0; r < 7; r++) {                                     \
            double dt = (measure_call);                                   \
            double ns = (dt * 1e9) / (double)iters;                       \
            if (ns < best) best = ns;                                     \
        }                                                                 \
        return best;                                                      \
    } while (0)

static double bench_binop(binop op, D128 a, D128 b) {
    CALIBRATE(measure_binop(op, a, b, iters));
}
static double bench_fma(D128 lhs, D128 rhs, D128 self) {
    CALIBRATE(measure_fma(lhs, rhs, self, iters));
}

// ---- operands ---------------------------------------------------------------

static D128 parse(const char *s) {
    D128 out;
    if (!d128_parse(&out, s)) fprintf(stderr, "parse failed: %s\n", s);
    return out;
}

int main(void) {
    // Same fixed operands as the Swift/Rust/Zig harnesses (per band).
    D128 sqa = parse("123456.789"),  sqb = parse("987654.321");            // SQ same-exp
    D128 nqa = parse("12345.678"),   nqb = parse("9876.54321");            // NQ near, no round
    D128 oqa = parse("1234567890123456789012345678901234");                // OQ 34-digit
    D128 oqb = parse("9876543210987654321098765432109876E-4");             //   overlap + round
    D128 fqa = parse("1.23456789E+30"), fqb = parse("9.87654321E-30");     // FQ swamped
    D128 a34 = parse("12345.67890123456789012345678901234");               // 34-digit
    D128 b34 = parse("98765.43210987654321098765432109876");
    D128 cdb = parse("98.76");   // div CD  non-PT small divisor
    D128 ptb = parse("1000");    // div PT  power-of-ten, Cy=1000
    D128 pt1 = parse("1E3");     // div PT1 power-of-ten, Cy=1

    printf("== decimal128-c fixed-operand (ns/op, _tte path; min over reps) ==\n");
    printf("op   band     ns/op\n");
    printf("%-9s %7.2f\n", "add SQ",  bench_binop(d128_add_tte,      sqa, sqb));
    printf("%-9s %7.2f\n", "sub SQ",  bench_binop(d128_subtract_tte, sqa, sqb));
    printf("%-9s %7.2f\n", "add NQ",  bench_binop(d128_add_tte,      nqa, nqb));
    printf("%-9s %7.2f\n", "sub NQ",  bench_binop(d128_subtract_tte, nqa, nqb));
    printf("%-9s %7.2f\n", "add OQ",  bench_binop(d128_add_tte,      oqa, oqb));
    printf("%-9s %7.2f\n", "sub OQ",  bench_binop(d128_subtract_tte, oqa, oqb));
    printf("%-9s %7.2f\n", "add FQ",  bench_binop(d128_add_tte,      fqa, fqb));
    printf("%-9s %7.2f\n", "sub FQ",  bench_binop(d128_subtract_tte, fqa, fqb));
    printf("%-9s %7.2f\n", "mul 34",  bench_binop(d128_multiply_tte, a34, b34));
    printf("%-9s %7.2f\n", "div 34",  bench_binop(d128_divide_tte,   a34, b34));
    printf("%-9s %7.2f\n", "div CD",  bench_binop(d128_divide_tte,   a34, cdb));
    printf("%-9s %7.2f\n", "div PT",  bench_binop(d128_divide_tte,   a34, ptb));
    printf("%-9s %7.2f\n", "div PT1", bench_binop(d128_divide_tte,   a34, pt1));

    // FMA: self + lhs*rhs. gen = genuinely-wide Barrett q256res; wide = fits-128
    // fast path (large-exp addend); near = small align gap.
    printf("%-9s %7.2f\n", "fma gen",  bench_fma(a34, b34, parse("2.5")));
    printf("%-9s %7.2f\n", "fma wide", bench_fma(a34, b34, parse("1E20")));
    printf("%-9s %7.2f\n", "fma near", bench_fma(nqa, nqb, a34));

    if (g_sink == 0x1234567) fprintf(stderr, "sink=%lld\n", (long long)g_sink);
    return 0;
}

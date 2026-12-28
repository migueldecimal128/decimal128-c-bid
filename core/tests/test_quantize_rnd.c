// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include <stdbool.h>
#include <stdio.h>

#include "Context.h"
#include "D128.h"
#include "D128ArithCompare.h"
#include "D128LogBScaleB.h"
#include "D128Parse.h"

// Residual: the quantize `_rnd` rung -- rounding carried as a value with NO flag
// sink. The (op, operands, result) value-sanity for quantize / scaleB / logB /
// sameQuantum / quantum / nextUp / nextDown now lives in the shared corpus
// (dectest ops quantize/scaleb/logb/samequantum/quantexp/nextplus/nextminus,
// dispatched by run_dectest). What remains here is the flag-free `_rnd` idiom,
// which no corpus op exercises (dectest quantize routes through the `_ctx`
// rung): direction is honored, and the `_rnd` result matches the `_ctx` rung
// fed the same direction.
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

static D128 P(const char *s) {
    D128 d;
    d128_parse(s, &d);
    return d;
}
static bool eqv(D128 a, const char *s) { return d128_cmp754Quiet(a, P(s)) == CMP754_EQ; }

static void test_roundingQuantizeHonorsDirection(void) {
    // 2.175 -> e-2 : toward-zero truncates to 2.17, ties-even rounds to 2.18.
    CHECK(eqv(d128_quantize_rnd(P("2.175"), P("0.01"), ROUND_TOWARD_ZERO), "2.17"),
          "quantize_rnd toward-zero truncates");
    CHECK(eqv(d128_quantize_rnd(P("2.175"), P("0.01"), ROUND_TIES_TO_EVEN), "2.18"),
          "quantize_rnd ties-even rounds");
}

static void test_rndAgreesWithCtx(void) {
    // The flag-free _rnd result equals the flag-bearing _ctx result fed the same
    // direction, across every rounding mode (they share the _rnd_ctxnull body).
    {
        const Round dirs[5] = {
            ROUND_TOWARD_ZERO, ROUND_TIES_TO_EVEN, ROUND_TOWARD_POSITIVE,
            ROUND_TOWARD_NEGATIVE, ROUND_TIES_TO_AWAY
        };
        for (int i = 0; i < 5; i++) {
            Flags fl = flags_make();
            Context ctx = context_make(dirs[i], &fl);
            CHECK(d128_cmp754Quiet(d128_quantize_rnd(P("2.175"), P("0.01"), dirs[i]),
                                      d128_quantize_ctx(P("2.175"), P("0.01"), &ctx)) == CMP754_EQ,
                  "quantize_rnd == quantize_ctx for direction %d", dirs[i]);
        }
    }
}

static void test_ctxnullRung(void) {
    // _ctxnull: NULL means TiesToEven and no flags (the _tte result); a context gives
    // its direction and receives the flags (the _ctx result, inexact raised).
    CHECK(d128_cmp754Quiet(d128_quantize_ctxnull(P("2.175"), P("0.01"), NULL),
                              d128_quantize_tte(P("2.175"), P("0.01"))) == CMP754_EQ,
          "quantize_ctxnull(NULL) == quantize_tte");
    CHECK(eqv(d128_quantize_ctxnull(P("2.175"), P("0.01"), NULL), "2.18"),
          "quantize_ctxnull(NULL) rounds ties to even");
    Flags fl = flags_make();
    Context ctx = context_make(ROUND_TOWARD_ZERO, &fl);
    CHECK(eqv(d128_quantize_ctxnull(P("2.175"), P("0.01"), &ctx), "2.17"),
          "quantize_ctxnull(&ctx) takes the context's direction");
    CHECK(flags_isSet(&fl, EXC754_INEXACT), "quantize_ctxnull(&ctx) raises inexact");
}

int main(void) {
    test_roundingQuantizeHonorsDirection();
    test_rndAgreesWithCtx();
    test_ctxnullRung();
    if (failures == 0) {
        printf("quantize: all checks passed\n");
        return 0;
    }
    fprintf(stderr, "quantize: %d failure(s)\n", failures);
    return 1;
}

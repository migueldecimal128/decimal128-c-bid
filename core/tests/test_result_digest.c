// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Result digests (PortParityCheckWorkOrder.md, check C1). Every core computes
// the digests in resources/rosetta/digests.tsv from the same generated inputs:
// a hash of the BID128 result and the exception flags of every call. A
// difference in any result, in any port, changes the digest. The generator,
// operands and hash are specified in resources/rosetta/digests.md.
//
// Lines whose digest is "-" are computed and printed, for recording. Set
// PARITY_DIGEST_RECORD=1 to print every line instead of checking it.

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Context.h"
#include "D128.h"
#include "D128ArithAdd.h"
#include "D128ArithDiv.h"
#include "D128ArithFma.h"
#include "D128ArithMul.h"
#include "D128ArithSub.h"
#include "D128CodecBid.h"
#include "D128Compound.h"
#include "D128Exp.h"
#include "D128Log.h"
#include "D128LogBScaleB.h"
#include "D128LogP1ExpM1.h"
#include "D128Parse.h"
#include "D128Pow.h"
#include "D128Powr.h"
#include "D128Hypot.h"
#include "D128Hyperbolic.h"
#include "D128InverseTrig.h"
#include "D128RSqrt.h"
#include "D128Pown.h"
#include "D128Rootn.h"
#include "D128Sqrt.h"
#include "D128Trig.h"
#include "D128TrigPi.h"
#include "Flags.h"

#ifndef DIGEST_RESOURCES_DIR
#define DIGEST_RESOURCES_DIR "resources"
#endif

// SplitMix64, as in digests.md.
typedef struct {
    uint64_t state;
} DigestRng;

// The SplitMix64 output function.
static uint64_t digestMix(uint64_t z) {
    z = (z ^ (z >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94D049BB133111EB);
    return z ^ (z >> 31);
}

static uint64_t digestNext(DigestRng *rng) {
    rng->state += UINT64_C(0x9E3779B97F4A7C15);
    return digestMix(rng->state);
}

// A decimal operand string (digests.md, "Operands"). buf holds at least 64 bytes.
static void digestDecimalString(DigestRng *rng, char *buf) {
    uint64_t c = digestNext(rng) % 16;
    if (c == 0) {
        uint64_t k = digestNext(rng) % 6;
        if (k == 0) {
            strcpy(buf, "NaN");
            return;
        }
        if (k == 1) {
            strcpy(buf, "-NaN");
            return;
        }
        if (k == 2) {
            strcpy(buf, "sNaN");
            return;
        }
        if (k == 3) {
            strcpy(buf, "Inf");
            return;
        }
        if (k == 4) {
            strcpy(buf, "-Inf");
            return;
        }
        uint64_t s = digestNext(rng) % 2;
        int e = (int)(digestNext(rng) % 41) - 20;
        snprintf(buf, 64, "%s0E%d", (s == 1) ? "-" : "", e);
        return;
    }
    uint64_t s = digestNext(rng) % 2;
    int n = 1 + (int)(digestNext(rng) % 34);
    int pos = 0;
    if (s == 1) {
        buf[pos] = '-';
        pos += 1;
    }
    int i = 0;
    while (i < n) {
        buf[pos] = (char)('0' + (int)(digestNext(rng) % 10));
        pos += 1;
        i += 1;
    }
    int q = 0;
    if (c <= 2) {
        q = (int)(digestNext(rng) % 12288) - 6176;
    } else {
        int e = (int)(digestNext(rng) % 41) - 20;
        q = e - (n - 1);
    }
    snprintf(buf + pos, (size_t)(64 - pos), "E%d", q);
}

static D128 digestDecimal(DigestRng *rng) {
    char text[64];
    digestDecimalString(rng, text);
    D128 x;
    if (!d128_parse(&x, text)) {
        fprintf(stderr, "digest operand did not parse: %s\n", text);
        exit(2);
    }
    return x;
}

// An integer operand in [-1000, 1000].
static int digestInteger(DigestRng *rng) {
    return (int)(digestNext(rng) % 2001) - 1000;
}

// One call of op, drawing its operands in argument order.
static D128 digestCall(const char *op, DigestRng *rng, Round mode, Context *ctx) {
    if (strcmp(op, "sqrt") == 0) {
        return d128_sqrt_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "exp") == 0) {
        return d128_exp_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "exp10") == 0) {
        return d128_exp10_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "expm1") == 0) {
        return d128_expm1_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "exp10m1") == 0) {
        return d128_exp10m1_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "exp2") == 0) {
        return d128_exp2_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "exp2m1") == 0) {
        return d128_exp2m1_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "log2") == 0) {
        return d128_log2_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "rSqrt") == 0) {
        return d128_rSqrt_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "sinh") == 0) {
        return d128_sinh_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "cosh") == 0) {
        return d128_cosh_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "tanh") == 0) {
        return d128_tanh_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "asinh") == 0) {
        return d128_asinh_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "acosh") == 0) {
        return d128_acosh_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "atanh") == 0) {
        return d128_atanh_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "sin") == 0) {
        return d128_sin_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "cos") == 0) {
        return d128_cos_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "tan") == 0) {
        return d128_tan_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "asin") == 0) {
        return d128_asin_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "acos") == 0) {
        return d128_acos_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "atan") == 0) {
        return d128_atan_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "sinPi") == 0) {
        return d128_sinPi_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "cosPi") == 0) {
        return d128_cosPi_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "tanPi") == 0) {
        return d128_tanPi_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "asinPi") == 0) {
        return d128_asinPi_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "acosPi") == 0) {
        return d128_acosPi_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "atanPi") == 0) {
        return d128_atanPi_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "log") == 0) {
        return d128_log_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "logp1") == 0) {
        return d128_logp1_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "log10") == 0) {
        return d128_log10_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "log10p1") == 0) {
        return d128_log10p1_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if (strcmp(op, "log2p1") == 0) {
        return d128_log2p1_rnd_ctxnull(digestDecimal(rng), mode, ctx);
    }
    if ((strcmp(op, "compound") == 0) || (strcmp(op, "pown") == 0) || (strcmp(op, "rootn") == 0)) {
        D128 x = digestDecimal(rng);
        int n = digestInteger(rng);
        if (strcmp(op, "compound") == 0) {
            return d128_compound_rnd_ctxnull(x, n, mode, ctx);
        }
        if (strcmp(op, "pown") == 0) {
            return d128_pown_rnd_ctxnull(x, n, mode, ctx);
        }
        return d128_rootn_rnd_ctxnull(x, n, mode, ctx);
    }
    D128 x = digestDecimal(rng);
    D128 y = digestDecimal(rng);
    if (strcmp(op, "add") == 0) {
        return d128_add_rnd_ctxnull(x, y, mode, ctx);
    }
    if (strcmp(op, "subtract") == 0) {
        return d128_subtract_rnd_ctxnull(x, y, mode, ctx);
    }
    if (strcmp(op, "multiply") == 0) {
        return d128_multiply_rnd_ctxnull(x, y, mode, ctx);
    }
    if (strcmp(op, "divide") == 0) {
        return d128_divide_rnd_ctxnull(x, y, mode, ctx);
    }
    if (strcmp(op, "pow") == 0) {
        return d128_pow_rnd_ctxnull(x, y, mode, ctx);
    }
    if (strcmp(op, "powr") == 0) {
        return d128_powr_rnd_ctxnull(x, y, mode, ctx);
    }
    if (strcmp(op, "hypot") == 0) {
        return d128_hypot_rnd_ctxnull(x, y, mode, ctx);
    }
    if (strcmp(op, "quantize") == 0) {
        return d128_quantize_rnd_ctxnull(x, y, mode, ctx);
    }
    // The first operand drawn is the first argument: atan2(y, x) is called with (x, y) here.
    if (strcmp(op, "atan2") == 0) {
        return d128_atan2_rnd_ctxnull(x, y, mode, ctx);
    }
    if (strcmp(op, "atan2Pi") == 0) {
        return d128_atan2Pi_rnd_ctxnull(x, y, mode, ctx);
    }
    if (strcmp(op, "fma") == 0) {
        D128 z = digestDecimal(rng);
        return d128_fma_rnd_ctxnull(x, y, z, mode, ctx);
    }
    fprintf(stderr, "digests.tsv: unknown op %s\n", op);
    exit(2);
}

// The digest of one table line (digests.md, "Digest").
static uint64_t digestLine(const char *op, int mode, int count, uint64_t seed) {
    DigestRng rng = { seed };
    uint64_t h = 0;
    int i = 0;
    while (i < count) {
        Flags flags = flags_make();
        Context ctx = context_make((Round)mode, &flags);
        U128 r = d128_to_bid128(digestCall(op, &rng, (Round)mode, &ctx));
        uint64_t lo = (uint64_t)r.dw0;
        uint64_t hi = (uint64_t)r.dw1;
        uint64_t f = (uint64_t)flags_raw(&flags);
        h = digestMix(h ^ lo);
        h = digestMix(h ^ hi);
        h = digestMix(h ^ f);
        i += 1;
    }
    return h;
}

// The test: every line of digests.tsv. Returns the number of failures.
static int test_resultDigests(void) {
    const char *rec = getenv("PARITY_DIGEST_RECORD");
    bool record = (rec != NULL) && (strcmp(rec, "1") == 0);
    const char *path = DIGEST_RESOURCES_DIR "/rosetta/digests.tsv";
    FILE *fp = fopen(path, "r");
    if (fp == NULL) {
        fprintf(stderr, "result_digest: cannot open %s\n", path);
        return 1;
    }
    char line[256];
    int failures = 0;
    int checked = 0;
    while (fgets(line, (int)sizeof line, fp) != NULL) {
        if ((line[0] == '#') || (line[0] == '\n')) {
            continue;
        }
        char op[32];
        int mode = 0;
        int count = 0;
        uint64_t seed = 0;
        char expected[32];
        if (sscanf(line, "%31s %d %d %" SCNu64 " %31s", op, &mode, &count, &seed, expected) != 5) {
            fprintf(stderr, "digests.tsv: bad line %s", line);
            failures += 1;
            continue;
        }
        char got[17];
        snprintf(got, sizeof got, "%016" PRIx64, digestLine(op, mode, count, seed));
        if (record || (strcmp(expected, "-") == 0)) {
            printf("%s\t%d\t%d\t%" PRIu64 "\t%s\n", op, mode, count, seed, got);
            continue;
        }
        if (strcmp(got, expected) != 0) {
            fprintf(stderr, "FAIL digest %s mode %d: expected %s, got %s\n", op, mode, expected, got);
            failures += 1;
        }
        checked += 1;
    }
    fclose(fp);
    if (!record && (checked == 0)) {
        fprintf(stderr, "result_digest: no recorded digests\n");
        return 1;
    }
    if (failures == 0) {
        printf("result_digest: %d digests match\n", checked);
    }
    return failures;
}

int main(void) {
    int failures = test_resultDigests();
    if (failures != 0) {
        fprintf(stderr, "result_digest: %d failure(s)\n", failures);
        return 1;
    }
    return 0;
}

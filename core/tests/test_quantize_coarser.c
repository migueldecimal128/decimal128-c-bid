// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include <inttypes.h>
#include <stdio.h>

#include "Context.h"
#include "D128LogBScaleB.h"
#include "core_test.h"

// quantize to a coarser quantum (d128_quantize_slow_rnd_ctxnull's exact-division
// path, and the inline one-word entry ahead of it) against the general body,
// bit for bit with the same flags, in every direction but Round05Up and with no
// context. Coefficients of 0 to 34 digits, with ties and runs of nines and
// zeros below the cut made likely, at exponents near zero and near both ends.

static bool sameBits(D128 a, D128 b) { return d128_bitwiseEQ(a, b); }

static uint64_t rngState = 0x9E3779B97F4A7C15u;
static uint64_t rnd64(void) { // splitmix64
    uint64_t z = (rngState += 0x9E3779B97F4A7C15u);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
}
static int rndN(int n) { return (int)(rnd64() % (uint64_t)n); }

static void test_matchesGeneral(void) {
    static const Round dirs[] = {
        ROUND_TIES_TO_EVEN, ROUND_TIES_TO_AWAY, ROUND_TOWARD_ZERO,
        ROUND_TOWARD_POSITIVE, ROUND_TOWARD_NEGATIVE, ROUND_AWAY_FROM_ZERO,
    };
    char s[64], t[32];
    for (int i = 0; i < 300000; i++) {
        int n = rndN(35), qx = rndN(80) - 40;
        switch (rndN(8)) {
        case 0: qx = -6176 + rndN(40); break;
        case 1: qx = 6111 - rndN(40); break;
        }
        int qy = qx + rndN(40) - 3;
        if (qy < -6176 || qy > 6111) continue;
        int len = 0;
        if (rndN(2)) s[len++] = '-';
        if (n == 0) s[len++] = '0';
        for (int j = 0; j < n; j++) {
            int r = rndN(4);
            s[len++] = r == 0 ? '0' : r == 1 ? '9' : r == 2 ? '5' : (char)('0' + rndN(10));
        }
        snprintf(s + len, sizeof s - (size_t)len, "E%d", qx);
        snprintf(t, sizeof t, "%dE%d", rndN(1000), qy);
        D128 x = dec(s), y = dec(t);
        CHECK(d128_qExp(x) == qx && d128_qExp(y) == qy, "operands %s %s", s, t);
        for (int k = 0; k < 6; k++) {
            Flags gotFl = flags_make(), wantFl = flags_make();
            Context got = context_make(dirs[k], &gotFl), want = context_make(dirs[k], &wantFl);
            D128 a = d128_quantize_rnd_ctxnull(x, y, dirs[k], &got);
            D128 b = d128_quantize_general_rnd_ctxnull(x, y, dirs[k], &want);
            CHECK(sameBits(a, b) && flags_eq(&gotFl, &wantFl),
                  "quantize(%s, %s) direction %d: %s flags %" PRId64 ", general %s flags %" PRId64,
                  s, t, dirs[k], fmt(a, FORMAT_AUTO), flags_raw(&gotFl), fmt(b, FORMAT_AUTO), flags_raw(&wantFl));
            CHECK(sameBits(d128_quantize_rnd_ctxnull(x, y, dirs[k], NULL),
                           d128_quantize_general_rnd_ctxnull(x, y, dirs[k], NULL)),
                  "quantize(%s, %s) direction %d with a NULL context", s, t, dirs[k]);
        }
    }
}

// The coarser path's one-word branch: reached, with the one-word entry in
// front, only below a target quantum of -6143. One-word coefficients up to
// 2^64 - 1 (above 2^63 too) at every d in 1..19, against the general body.
static void test_oneWordBelowEntry(void) {
    static const Round dirs[] = {
        ROUND_TIES_TO_EVEN, ROUND_TIES_TO_AWAY, ROUND_TOWARD_ZERO,
        ROUND_TOWARD_POSITIVE, ROUND_TOWARD_NEGATIVE, ROUND_AWAY_FROM_ZERO,
    };
    static const char *coeffs[] = {
        "18446744073709551615", "18446744073709551614", "9223372036854775808", "9223372036854775807",
        "10000000000000000000", "9999999999999999999", "15000000000000000000", "12345678901234567895",
        "5", "15", "25", "1", "0",
    };
    char s[64], t[32];
    for (size_t i = 0; i < sizeof coeffs / sizeof coeffs[0]; i++) {
        for (int d = 1; d <= 19; d++) {
            for (int qy = -6176 + d; qy <= -6140; qy += 3) {
                if (qy - d < -6176) continue;
                for (int neg = 0; neg < 2; neg++) {
                    snprintf(s, sizeof s, "%s%sE%d", neg ? "-" : "", coeffs[i], qy - d);
                    snprintf(t, sizeof t, "1E%d", qy);
                    D128 x = dec(s), y = dec(t);
                    for (int k = 0; k < 6; k++) {
                        Flags gotFl = flags_make(), wantFl = flags_make();
                        Context got = context_make(dirs[k], &gotFl), want = context_make(dirs[k], &wantFl);
                        D128 a = d128_quantize_rnd_ctxnull(x, y, dirs[k], &got);
                        D128 b = d128_quantize_general_rnd_ctxnull(x, y, dirs[k], &want);
                        CHECK(sameBits(a, b) && flags_eq(&gotFl, &wantFl),
                              "quantize(%s, %s) direction %d: %s, general %s", s, t, dirs[k],
                              fmt(a, FORMAT_AUTO), fmt(b, FORMAT_AUTO));
                    }
                }
            }
        }
    }
}

int main(void) {
    test_matchesGeneral();
    test_oneWordBelowEntry();
    return finish("test_quantize_coarser");
}

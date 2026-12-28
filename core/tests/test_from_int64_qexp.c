// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include <inttypes.h>
#include <limits.h>

#include "Context.h"
#include "D128LogBScaleB.h"
#include "core_test.h"

// d128_fromInt64QExp_ctxnull: n * 10^qExp from a signed coefficient and a
// quantum exponent. In range it packs exactly; out of range it is scaleB. The
// reference for both is scaleB of the parsed integer, compared bit for bit with
// the same flags, in every rounding direction.

static bool sameBits(D128 a, D128 b) { return d128_bitwiseEQ(a, b); }

static D128 parsedInt(int64_t n) {
    char s[32];
    snprintf(s, sizeof s, "%" PRId64, n);
    return dec(s);
}

static void test_packsInRange(void) {
    D128 x = d128_fromInt64QExp_ctxnull(1234, -2, NULL);
    CHECK(strcmp(fmt(x, FORMAT_AUTO), "12.34") == 0, "1234e-2 is %s", fmt(x, FORMAT_AUTO));
    CHECK(d128_qExp(x) == -2, "1234e-2 keeps qExp -2");

    x = d128_fromInt64QExp_ctxnull(-1234, -2, NULL);
    CHECK(strcmp(fmt(x, FORMAT_AUTO), "-12.34") == 0, "-1234e-2 is %s", fmt(x, FORMAT_AUTO));

    x = d128_fromInt64QExp_ctxnull(0, -2, NULL);
    CHECK(strcmp(fmt(x, FORMAT_AUTO), "0.00") == 0, "0e-2 is %s", fmt(x, FORMAT_AUTO));
    CHECK(!d128_signFlag(x), "0e-2 is +0");

    x = d128_fromInt64QExp_ctxnull(INT64_MIN, 0, NULL);
    CHECK(strcmp(fmt(x, FORMAT_AUTO), "-9223372036854775808") == 0, "INT64_MIN is %s",
          fmt(x, FORMAT_AUTO));

    x = d128_fromInt64QExp_ctxnull(INT64_MAX, 6111, NULL);
    CHECK(strcmp(fmt(x, FORMAT_AUTO), "9.223372036854775807E+6129") == 0, "INT64_MAX e6111 is %s",
          fmt(x, FORMAT_AUTO));
    CHECK(d128_qExp(x) == 6111, "INT64_MAX e6111 keeps qExp 6111");

    x = d128_fromInt64QExp_ctxnull(-1, -6176, NULL);
    CHECK(strcmp(fmt(x, FORMAT_AUTO), "-1E-6176") == 0, "-1e-6176 is %s", fmt(x, FORMAT_AUTO));
}

static void test_outOfRange(void) {
    Flags fl = flags_make();
    Context ctx = context_make(ROUND_TIES_TO_EVEN, &fl);

    // Clamped: 5e6112 is 50e6111, exact.
    D128 x = d128_fromInt64QExp_ctxnull(5, 6112, &ctx);
    CHECK(strcmp(fmt(x, FORMAT_AUTO), "5.0E+6112") == 0, "5e6112 is %s", fmt(x, FORMAT_AUTO));
    CHECK(flags_raw(&fl) == 0, "5e6112 signals nothing");

    // Overflow.
    x = d128_fromInt64QExp_ctxnull(1, 6200, &ctx);
    CHECK(d128_isInfinite(x) && !d128_signFlag(x), "1e6200 is +inf");
    CHECK(flags_isSet(&fl, EXC754_OVERFLOW) && flags_isSet(&fl, EXC754_INEXACT), "1e6200 overflows");

    // Rounded below the subnormal range: 15e-6177 ties to 2e-6176.
    flags_clearAll(&fl);
    x = d128_fromInt64QExp_ctxnull(15, -6177, &ctx);
    CHECK(strcmp(fmt(x, FORMAT_AUTO), "2E-6176") == 0, "15e-6177 is %s", fmt(x, FORMAT_AUTO));
    CHECK(flags_isSet(&fl, EXC754_UNDERFLOW) && flags_isSet(&fl, EXC754_INEXACT), "15e-6177 underflows");

    // Extreme exponents.
    x = d128_fromInt64QExp_ctxnull(-1, INT_MAX, NULL);
    CHECK(d128_isInfinite(x) && d128_signFlag(x), "-1e(INT_MAX) is -inf");
    x = d128_fromInt64QExp_ctxnull(1, INT_MIN, NULL);
    CHECK(d128_isZero(x), "1e(INT_MIN) is 0");
}

static void test_matchesScaleB(void) {
    static const int64_t ns[] = {
        0, 1, -1, 9, -10, 1234, -1234, 999999999999999999, INT64_MAX, -INT64_MAX, INT64_MIN,
        5000000000000000000, 15, 25, -35,
    };
    static const int qs[] = {
        INT_MIN, -100000, -6200, -6195, -6177, -6176, -6175, -2, 0, 2, 6100, 6110, 6111, 6112,
        6125, 6129, 6130, 6145, 6146, 6200, 100000, INT_MAX,
    };
    static const Round dirs[] = {
        ROUND_TIES_TO_EVEN, ROUND_TIES_TO_AWAY, ROUND_TOWARD_ZERO, ROUND_TOWARD_POSITIVE,
        ROUND_TOWARD_NEGATIVE, ROUND_AWAY_FROM_ZERO, ROUND_05_UP,
    };
    for (size_t i = 0; i < sizeof ns / sizeof ns[0]; i++) {
        D128 n = parsedInt(ns[i]);
        for (size_t j = 0; j < sizeof qs / sizeof qs[0]; j++) {
            for (size_t k = 0; k < sizeof dirs / sizeof dirs[0]; k++) {
                Flags gotFl = flags_make(), wantFl = flags_make();
                Context got = context_make(dirs[k], &gotFl), want = context_make(dirs[k], &wantFl);
                D128 x = d128_fromInt64QExp_ctxnull(ns[i], qs[j], &got);
                D128 y = d128_scaleB_ctxnull(n, qs[j], &want);
                CHECK(sameBits(x, y) && flags_eq(&gotFl, &wantFl),
                      "n=%" PRId64 " qExp=%d direction %d: %s flags %" PRId64 ", scaleB %s flags %" PRId64,
                      ns[i], qs[j], dirs[k], fmt(x, FORMAT_AUTO), flags_raw(&gotFl), fmt(y, FORMAT_AUTO),
                      flags_raw(&wantFl));
            }
            CHECK(sameBits(d128_fromInt64QExp_ctxnull(ns[i], qs[j], NULL),
                           d128_scaleB_ctxnull(n, qs[j], NULL)),
                  "n=%" PRId64 " qExp=%d with a NULL context", ns[i], qs[j]);
        }
    }
}

int main(void) {
    test_packsInRange();
    test_outOfRange();
    test_matchesScaleB();
    return finish("test_from_int64_qexp");
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128LOGP1EXPM1_H
#define DECIMAL128C_CORE_D128LOGP1EXPM1_H

// IEEE 754-2019 Section 9.2 lnp1, log2p1, log10p1, expm1, exp2m1, exp10m1. A finite non-zero
// x is computed in fixed point (FixedPointElementary.c, decimal128-c-libbid's method),
// which decides nearly every result, or else in multiple precision to as many digits as
// the rounding needs (MultiPrecisionElementary.c, Go's math/decimal method), then
// rounded once: correctly rounded in every rounding direction.
// The exact results are log2p1(x) = k for 1 + x = 2^k, log10p1(x) = k for
// 1 + x = 10^k, and exp2m1(k) = 2^k - 1 and exp10m1(k) = 10^k - 1 for an integer k
// when 34 digits hold them.

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 9.2 lnp1(x) = ln(1 + x), correctly rounded: accurate for
// x near 0, where ln(1 + x) composed in decimal128 loses digits.
D128 d128_logp1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_logp1_tte(D128 x);
D128 d128_logp1_rnd(D128 x, Round rnd);
D128 d128_logp1_ctx(D128 x, Context *ctx);

D128 d128_log2p1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_log2p1_tte(D128 x);
D128 d128_log2p1_rnd(D128 x, Round rnd);
D128 d128_log2p1_ctx(D128 x, Context *ctx);

D128 d128_log10p1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_log10p1_tte(D128 x);
D128 d128_log10p1_rnd(D128 x, Round rnd);
D128 d128_log10p1_ctx(D128 x, Context *ctx);

D128 d128_expm1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_expm1_tte(D128 x);
D128 d128_expm1_rnd(D128 x, Round rnd);
D128 d128_expm1_ctx(D128 x, Context *ctx);

D128 d128_exp2m1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_exp2m1_tte(D128 x);
D128 d128_exp2m1_rnd(D128 x, Round rnd);
D128 d128_exp2m1_ctx(D128 x, Context *ctx);

D128 d128_exp10m1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_exp10m1_tte(D128 x);
D128 d128_exp10m1_rnd(D128 x, Round rnd);
D128 d128_exp10m1_ctx(D128 x, Context *ctx);

#endif

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128TRIG_H
#define DECIMAL128C_CORE_D128TRIG_H

// IEEE 754-2019 Section 9.2 sin, cos and tan of x in radians, correctly rounded in every
// rounding direction. Only sin(+-0), tan(+-0) (+-0) and cos(+-0) (+1) are exact, with the
// preferred exponent 0 (9.2.1, 9.2.2): the sine, cosine and tangent of a nonzero algebraic number
// are transcendental (Lindemann-Weierstrass). sin, cos and tan of an infinity are invalid.

#include "Context.h"
#include "D128.h"
#include "Round.h"

D128 d128_sin_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_sin_tte(D128 x);
D128 d128_sin_rnd(D128 x, Round rnd);
D128 d128_sin_ctx(D128 x, Context *ctx);

D128 d128_cos_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_cos_tte(D128 x);
D128 d128_cos_rnd(D128 x, Round rnd);
D128 d128_cos_ctx(D128 x, Context *ctx);

D128 d128_tan_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_tan_tte(D128 x);
D128 d128_tan_rnd(D128 x, Round rnd);
D128 d128_tan_ctx(D128 x, Context *ctx);

#endif

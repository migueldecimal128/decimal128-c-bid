// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128INVERSETRIG_H
#define DECIMAL128C_CORE_D128INVERSETRIG_H

// IEEE 754-2019 Section 9.2 asin, acos, atan and atan2 in radians, and asinPi, acosPi, atanPi and
// atan2Pi in half-revolutions, correctly rounded in every rounding direction. Table 9.1's domains
// (asin, acos, asinPi, acosPi of |x| > 1 are invalid) and 9.2.1's special values; the exact
// results take the preferred exponent 0 (9.2.2). Only zeros and the half-revolution forms at
// their rational points are exact: asinPi(+-1) = +-1/2, acosPi(0) = 1/2, acosPi(-1) = 1,
// acosPi(1) = acos(1) = +0, atanPi(+-1) = +-1/4, atanPi(+-inf) = +-1/2, atan2Pi(y, x) at |y| = |x|
// (+-1/4, +-3/4), and 9.2.1's constants of atan2Pi. atan2(y, x) and atan2Pi(y, x) take y first.

#include "Context.h"
#include "D128.h"
#include "Round.h"

D128 d128_asin_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_asin_tte(D128 x);
D128 d128_asin_rnd(D128 x, Round rnd);
D128 d128_asin_ctx(D128 x, Context *ctx);

D128 d128_acos_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_acos_tte(D128 x);
D128 d128_acos_rnd(D128 x, Round rnd);
D128 d128_acos_ctx(D128 x, Context *ctx);

D128 d128_atan_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_atan_tte(D128 x);
D128 d128_atan_rnd(D128 x, Round rnd);
D128 d128_atan_ctx(D128 x, Context *ctx);

D128 d128_atan2_rnd_ctxnull(D128 y, D128 x, Round rounding, Context *ctxnull);
D128 d128_atan2_tte(D128 y, D128 x);
D128 d128_atan2_rnd(D128 y, D128 x, Round rnd);
D128 d128_atan2_ctx(D128 y, D128 x, Context *ctx);

D128 d128_asinPi_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_asinPi_tte(D128 x);
D128 d128_asinPi_rnd(D128 x, Round rnd);
D128 d128_asinPi_ctx(D128 x, Context *ctx);

D128 d128_acosPi_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_acosPi_tte(D128 x);
D128 d128_acosPi_rnd(D128 x, Round rnd);
D128 d128_acosPi_ctx(D128 x, Context *ctx);

D128 d128_atanPi_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_atanPi_tte(D128 x);
D128 d128_atanPi_rnd(D128 x, Round rnd);
D128 d128_atanPi_ctx(D128 x, Context *ctx);

D128 d128_atan2Pi_rnd_ctxnull(D128 y, D128 x, Round rounding, Context *ctxnull);
D128 d128_atan2Pi_tte(D128 y, D128 x);
D128 d128_atan2Pi_rnd(D128 y, D128 x, Round rnd);
D128 d128_atan2Pi_ctx(D128 y, D128 x, Context *ctx);

#endif

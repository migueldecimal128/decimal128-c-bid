// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "WidePrecisionKernel.h"

#include <math.h> // atan, floor, frexp, ldexp, log, sqrt

#include "Finalize.h" // finalize_128_ctxnull
#include "Residue.h"
#include "WidePrecisionTables.h"

#define BN 6
#include "WidePrecisionArithmeticBody.h"
#include "WidePrecisionKernelBody.h"
#undef BN
#define BN 12
#include "WidePrecisionArithmeticBody.h"
#include "WidePrecisionKernelBody.h"
#undef BN

D128 widePrecisionHyperbolic(WideHyperbolic fn, bool neg, u128 c, int q, Round rounding, Context *ctxnull) {
    D128 r;
    if (hyperbolic_w6(fn, neg, c, q, rounding, ctxnull, &r)) { return r; }
    if (hyperbolic_w12(fn, neg, c, q, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

D128 widePrecisionTrigPi(WideTrigPi fn, bool neg, u128 n, int k, int a, Round rounding, Context *ctxnull) {
    D128 r;
    if (trigPi_w6(fn, neg, n, k, a, rounding, ctxnull, &r)) { return r; }
    if (trigPi_w12(fn, neg, n, k, a, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

D128 widePrecisionTrig(WideTrig fn, bool xneg, u128 c, int q, Round rounding, Context *ctxnull) {
    D128 r;
    if (trig_w6(fn, xneg, c, q, rounding, ctxnull, &r)) { return r; }
    if (trig_w12(fn, xneg, c, q, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

D128 widePrecisionAngle(WideArc fn, bool pi, bool neg, bool left, u128 yc, int yq, u128 xc, int xq, Round rounding,
                        Context *ctxnull) {
    D128 r;
    if (angle_w6(fn, pi, neg, left, yc, yq, xc, xq, rounding, ctxnull, &r)) { return r; }
    if (angle_w12(fn, pi, neg, left, yc, yq, xc, xq, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

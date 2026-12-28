// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "Base2FloatKernel.h"

#include <math.h> // atan, floor, frexp, ldexp, log, sqrt

#include "Finalize.h" // finalize_128_ctxnull
#include "Residue.h"
#include "Base2FloatTables.h"

#define BASE2_FLOAT_BIT_COUNT 384
#include "Base2FloatBody.h"
#include "Base2FloatKernelBody.h"
#undef BN
#undef BASE2_FLOAT_BIT_COUNT
#define BASE2_FLOAT_BIT_COUNT 768
#include "Base2FloatBody.h"
#include "Base2FloatKernelBody.h"
#undef BN
#undef BASE2_FLOAT_BIT_COUNT

D128 base2FloatHyperbolic(HyperbolicFunction fn, bool neg, u128 c, int q, Round rounding, Context *ctxnull) {
    D128 r;
    if (hyperbolic_base2Float384(fn, neg, c, q, rounding, ctxnull, &r)) { return r; }
    if (hyperbolic_base2Float768(fn, neg, c, q, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

D128 base2FloatTrigPi(TrigPiFunction fn, bool neg, u128 n, int k, int a, Round rounding, Context *ctxnull) {
    D128 r;
    if (trigPi_base2Float384(fn, neg, n, k, a, rounding, ctxnull, &r)) { return r; }
    if (trigPi_base2Float768(fn, neg, n, k, a, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

D128 base2FloatTrig(TrigFunction fn, bool xneg, u128 c, int q, Round rounding, Context *ctxnull) {
    D128 r;
    if (trig_base2Float384(fn, xneg, c, q, rounding, ctxnull, &r)) { return r; }
    if (trig_base2Float768(fn, xneg, c, q, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

D128 base2FloatAngle(ArcFunction fn, bool pi, bool neg, bool left, u128 yc, int yq, u128 xc, int xq, Round rounding,
                        Context *ctxnull) {
    D128 r;
    if (angle_base2Float384(fn, pi, neg, left, yc, yq, xc, xq, rounding, ctxnull, &r)) { return r; }
    if (angle_base2Float768(fn, pi, neg, left, yc, yq, xc, xq, rounding, ctxnull, &r)) { return r; }
    verify("12 words round every result", false);
    return D128_QNAN0;
}

// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128LOGBSCALEB_H
#define DECIMAL128C_CORE_D128LOGBSCALEB_H

#include <stdbool.h>
#include <stddef.h> // NULL
#include <stdint.h>

#include "Compiler.h" // PRIM_ALWAYS_INLINE
#include "Context.h"
#include "D128.h"
#include "Flags.h"
#include "PrimitiveTables.h" // pow10_128_dw0, recip5_64_m, recip5_64_s
#include "Round.h"
#include "U128Arith.h"       // mul_128_64x64

// IEEE 754-2019 Section 5.3.3 logB and scaleB, Section 5.7.3 sameQuantum, the
// quantum-exponent query, and Section 5.3.2 quantize. logB(x) returns the adjusted
// (scientific) exponent of x as a D128 and signals divisionByZero on a zero; scaleB(x,
// n) returns x * 10^n. quantize is the one operation here with the _tte / _rnd / _ctx
// / _rnd_ctxnull ladder.

// Returns `logB(x)` -- the adjusted (scientific) exponent as a `D128`,
// following IEEE 754-2019 Section 5.3.3.
//
// | Input           | Result                                    |
// |-----------------|-------------------------------------------|
// | finite non-zero | `D128.from(sciExp)`                 |
// | +/-0              | -inf, signals `divisionByZero`              |
// | +/-inf              | +inf                                        |
// | qNaN            | NaN (propagates, no flag)                 |
// | sNaN            | NaN, signals `invalidOperation`           |
D128 d128_logB_ctxnull(D128 x, Context *ctxnull);

// Returns `x * 10^pow10Delta`, rounded as needed within `ctx`.
//
// Equivalent to IEEE 754-2019 Section 5.3.3 `scaleB`.
//
// Infinities pass through unchanged; sNaNs signal `invalid_operation`.
D128 d128_scaleB_ctxnull(D128 x, int pow10Delta, Context *ctxnull);

// Returns `n * 10^qExp`: n is the signed coefficient and qExp the quantum
// exponent, as a Parquet or SQL DECIMAL(p, s) value gives them with qExp = -s.
// Every int64 fits in the 34-digit coefficient, so a qExp in -6176..6111 packs
// the two fields exactly, keeping qExp as the quantum, and signals nothing. A
// qExp outside that range gives `scaleB(n, qExp)`: the value rounded in ctx's
// rounding direction (ties to even when ctxnull is NULL), with overflow,
// underflow and inexact signaled as scaleB signals them. A zero n gives +0,
// never -0.
PRIM_ALWAYS_INLINE D128 d128_fromInt64QExp_ctxnull(int64_t n, int qExp, Context *ctxnull) {
    // Unsigned arithmetic, so INT64_MIN gives the magnitude 2^63.
    uint64_t mask = (uint64_t)(n >> 63);
    uint64_t magnitude = ((uint64_t)n ^ mask) - mask;
    uint64_t signBit = mask & (uint64_t)D128_HI64_SIGN;
    if (qExp >= -6176 && qExp <= 6111) {
        return d128_make((int64_t)magnitude, (int64_t)((uint64_t)d128_hi64OfQExp(qExp) | signBit));
    }
    return d128_scaleB_ctxnull(d128_make((int64_t)magnitude, d128_hi64OfQExp(0) | (int64_t)signBit), qExp, ctxnull);
}

// Returns `true` if `x` and `other` share the same *quantum* (same
// encoded exponent `qExp`), per IEEE 754-2019 Section 5.7.3.
//
// Two values have the same quantum when their exponents are identical
// after encoding, regardless of whether their numerical values are
// equal. For non-finite values: two infinities share a quantum; a NaN
// shares a quantum only with another NaN.
bool d128_isSameQuantum(D128 x, D128 other);

// The quantum (encoded exponent) of a finite x. A non-finite x signals
// invalidOperation and returns the minimum integer as a sentinel.
int64_t d128_quantumInt_ctxnull(D128 x, Context *ctxnull);

// quantize(x, y): x rescaled to the quantum (encoded exponent) of y, keeping
// x's sign (IEEE 754-2019 Section 5.3.2), out of line: every case the one-word
// entry below does not take. Both operands finite and y's exponent 1 to 34
// places above x's -- a computed value rounded to its unit -- is decided by an
// exact division by 10^d; the rest is the general body's.
D128 d128_quantize_slow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);

// The general body of quantize, with no coarser-quantum path: what
// d128_quantize_slow_rnd_ctxnull falls back on, and what tests compare it with.
D128 d128_quantize_general_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);

// quantize(x, y), its one-word entry inline in the caller as the add and multiply
// entries are. It takes x Case A with a coefficient below 2^64 (so canonical
// finite), y Case A (finite; its quantum is its exponent field) at a quantum of
// -6143 or more (so the result cannot be subnormal), and a change of quantum of
// at most 19 digits. To a coarser quantum the coefficient is divided by 10^k with
// one reciprocal multiply and rounded in the direction given, inexact signaled
// when digits are dropped; to a finer one it is multiplied by 10^k when the
// product stays below 2^112, so below 10^34. Round05Up and every other case go to
// d128_quantize_slow_rnd_ctxnull.
PRIM_ALWAYS_INLINE D128 d128_quantize_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    int qTarget = d128_qExp(y);
    int delta = d128_qExp(x) - qTarget;
    if (((uint64_t)d128_hi49(x) | d128_hi64SpecialTerm(d128_rawHi64(x)) | d128_hi64SpecialTerm(d128_rawHi64(y))) == 0
        && qTarget >= -6143 && (unsigned)(delta + 19) <= 38) {
        bool sign = d128_signFlag(x);
        uint64_t c = (uint64_t)d128_coeffLo64(x);
        if (delta < 0) {
            int k = -delta;
            uint64_t d = (uint64_t)pow10_128_dw0(k);
            U128 m = mul_128_64x64((int64_t)(c >> k), (int64_t)recip5_64_m(k));
            uint64_t q = (uint64_t)m.dw1 >> recip5_64_s(k);
            uint64_t r = c - q * d;
            uint64_t half = d >> 1;
            bool up;
            switch (rounding) {
            case ROUND_TIES_TO_EVEN:    up = r > half || (r == half && (q & 1)); break;
            case ROUND_TIES_TO_AWAY:    up = r >= half && r != 0; break;
            case ROUND_TOWARD_ZERO:     up = false; break;
            case ROUND_TOWARD_POSITIVE: up = r != 0 && !sign; break;
            case ROUND_TOWARD_NEGATIVE: up = r != 0 && sign; break;
            case ROUND_AWAY_FROM_ZERO:  up = r != 0; break;
            default: return d128_quantize_slow_rnd_ctxnull(x, y, rounding, ctxnull);
            }
            q += up; // q <= (2^64 - 1) / 10 + 1: no carry out of the word
            if (r != 0 && ctxnull != NULL) {
                flags_set(ctxnull->flags, EXC754_INEXACT);
            }
            return d128_fromSignQExpCoeff(sign, qTarget, fromLoHi_128_64x64((int64_t)q, 0));
        }
        U128 p = mul_128_64x64((int64_t)c, pow10_128_dw0(delta));
        if (((uint64_t)p.dw1 >> 48) == 0) {
            return d128_fromSignQExpCoeff(sign, qTarget, p);
        }
    }
    return d128_quantize_slow_rnd_ctxnull(x, y, rounding, ctxnull);
}

PRIM_ALWAYS_INLINE D128 d128_quantize_tte(D128 x, D128 y) {
    return d128_quantize_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, NULL);
}

PRIM_ALWAYS_INLINE D128 d128_quantize_rnd(D128 x, D128 y, Round rnd) {
    return d128_quantize_rnd_ctxnull(x, y, rnd, NULL);
}

PRIM_ALWAYS_INLINE D128 d128_quantize_ctx(D128 x, D128 y, Context *ctx) {
    return d128_quantize_rnd_ctxnull(x, y, ctx->round, ctx);
}

// The context's rounding direction and flags, or TiesToEven and no flags without a
// context: the rung for callers whose context may be NULL.
PRIM_ALWAYS_INLINE D128 d128_quantize_ctxnull(D128 x, D128 y, Context *ctxnull) {
    Round rounding = (ctxnull != NULL) ? ctxnull->round : ROUND_TIES_TO_EVEN;
    return d128_quantize_rnd_ctxnull(x, y, rounding, ctxnull);
}

#endif

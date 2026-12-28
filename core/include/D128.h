// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128_H
#define DECIMAL128C_CORE_D128_H

// This file holds the D128 value type, its field accessors, the classification
// predicates, and the finite and non-finite factories.
//
// Layout: raw BID128 (IEEE 754-2019 Section 3.5.2), two 64-bit limbs:
//   bidHi64 bit  63:      sign
//   bidHi64 bits 62..46:  the 17-bit combination field G
//   bidHi64 bits 45..0 and bidLo64: the 110-bit trailing significand T
// A Case A finite value (G0 G1 != 11) carries the biased exponent E = qExp +
// 6176 in bits 62..49 and the coefficient in the low 113 bits (bidHi64 bits
// 48..0 above bidLo64); it is canonical exactly when the coefficient is below
// 10^34. A Case B finite value (G0 G1 == 11, G0..G3 != 1111) has a coefficient
// of at least 2^113 > 10^34 and is never canonical. Specials:
//   INF:  G0..G4 == 11110     ushr_64_64(bidHi64, 58) & 0x1F == 0x1E
//   NAN:  G0..G4 == 11111     ushr_64_64(bidHi64, 58) & 0x1F == 0x1F
//   SNAN: NAN with G5 == 1    ushr_64_64(bidHi64, 57) & 0x3F == 0x3F
// A NaN's payload is T; it is canonical below 10^33 with G6..G16 zero.
//
// Any 128-bit pattern is a D128 (BID I/O is the identity). A non-canonical
// pattern reads as IEEE 754-2019 Section 3.5.2 says: an oversized coefficient
// (Case A at or above 10^34, every Case B) is a zero at its quantum, an
// oversized NaN payload is 0, and an infinity's trailing bits are ignored.
// Fast paths take only canonical finite operands (d128_isFiniteCanonical); slow
// paths canonicalize theirs at entry (D128_CANONICAL_ENTRY1/2/3); results are
// always canonical; the Section 5.5.1 copy operations pass bits through.
//
// In C: the field list (names, types, lo-first order per D23/D24) is the uniform
// cross-platform surface. Native 128-bit types never appear here; the coefficient is
// reached through the primitive U128 dword surface (PrimitiveLayer.md Section 5.2).

#include <stdbool.h>
#include <stdint.h>

#include "CalcBitLenDigitLen.h"
#include "Compiler.h"         // PRIM_UNLIKELY, for the D8 entry gate
#include "PrimitiveTables.h"
#include "Tier0.h"
#include "U128.h"
#include "U128Arith.h"
#include "Verify.h"

// D128 is 16-byte aligned, as _Decimal128 and __int128 are. C++ (the benchmark
// includes this header) spells C11's _Alignas as alignas; g++ rejects _Alignas.
#ifdef __cplusplus
#define D128_ALIGN16 alignas(16)
#else
#define D128_ALIGN16 _Alignas(16)
#endif
typedef struct {
    D128_ALIGN16 int64_t bidLo64;
    int64_t bidHi64;
} D128;

// MARK: - Layout of the high word
//
// Outside this file and D128.c, code reaches the fields only through the accessors
// below (d128_rawLo64, d128_rawHi64, d128_coeffLo64, ...), and every bit position of
// the high word that a fast path or kernel works with directly is one of these names.
// A grep for D128_HI64_ lists the code that knows the layout.
//
// D128_HI64_COEFF_BITS is the width of the coefficient's part of the high word:
// shifting a high word right by it leaves the sign and exponent bits alone.
#define D128_HI64_COEFF_BITS 49
#define D128_HI64_COEFF_MASK ((INT64_C(1) << D128_HI64_COEFF_BITS) - 1)
#define D128_HI64_SIGN_SHIFT 63
#define D128_HI64_SIGN ((int64_t)(UINT64_C(1) << D128_HI64_SIGN_SHIFT))
#define D128_HI64_QEXP_SHIFT 49
#define D128_HI64_QEXP_MASK (INT64_C(0x3FFF) << D128_HI64_QEXP_SHIFT)
#define D128_QEXP_BIAS 6176

// A finite constant, for static initializers, which need a constant expression:
// sign (0 or 1), quantum exponent, and a coefficient below 2^63.
#define D128_INIT_FINITE(sign, qExp, coeffLo64)                                        \
    {                                                                                  \
        .bidLo64 = (coeffLo64),                                                        \
        .bidHi64 = (int64_t)(((uint64_t)((qExp) + D128_QEXP_BIAS) << D128_HI64_QEXP_SHIFT) \
                           | ((uint64_t)(sign) << D128_HI64_SIGN_SHIFT))               \
    }

// MARK: - Constructors

// Memberwise: the raw words.
static inline D128 d128_make(int64_t bidLo64, int64_t bidHi64) {
    D128 d = {.bidLo64 = bidLo64, .bidHi64 = bidHi64};
    return d;
}

// From a packed qExp+sign field (low 15 bits) and a canonical coefficient.
static inline D128 d128_fromPackedQExpCoeff(int64_t qExpAndSignBit, U128 coeff) {
    verify("", ushr_64_64(qExpAndSignBit, 15) == 0);
    verify("", isLt_pow10_34_bool_128(coeff.dw0, coeff.dw1));
    // coeff < 10^34 < 2^113, so coeff.dw1 < 2^49 and the qExp/sign bits land
    // clear of it.
    D128 d;
    d.bidLo64 = coeff.dw0;
    d.bidHi64 = (int64_t)((uint64_t)qExpAndSignBit << 49) | coeff.dw1;
    return d;
}

// From an explicit sign, qExp, and canonical coefficient.
static inline D128 d128_fromSignQExpCoeff(bool sign, int32_t qExp, U128 coeff) {
    verify("", qExp >= -6176 && qExp <= 6111);
    verify("", isLt_pow10_34_bool_128(coeff.dw0, coeff.dw1));
    D128 d;
    d.bidLo64 = coeff.dw0;
    d.bidHi64 = (int64_t)(((uint64_t)((sign) ? 1 : 0) << D128_HI64_SIGN_SHIFT)
                          | ((uint64_t)(qExp + D128_QEXP_BIAS) << D128_HI64_QEXP_SHIFT)) | coeff.dw1;
    return d;
}

// From a signed integer value (the branching Swift `init(_ value: Int)`).
static inline D128 d128_fromInt64Value(int64_t value) {
    D128 d;
    if (value >= 0) {
        d.bidLo64 = value;
        d.bidHi64 = (int64_t)D128_QEXP_BIAS << D128_HI64_QEXP_SHIFT;
    } else {
        d.bidLo64 = -value;
        d.bidHi64 = D128_HI64_SIGN | ((int64_t)D128_QEXP_BIAS << D128_HI64_QEXP_SHIFT);
    }
    return d;
}

// MARK: - Field accessors

static inline int64_t d128_hi49(D128 x) { return x.bidHi64 & ((INT64_C(1) << 49) - 1); }

static inline int d128_signBit(D128 x) { return (int)ushr_64_64(x.bidHi64, 63); }

static inline bool d128_signFlag(D128 x) { return d128_signBit(x) != 0; }

static inline int d128_signMask(D128 x) {
    return (int)(x.bidHi64 >> 63);
}

// The encoded exponent (quantum) of a finite Case A x: the field as it stands, so
// meaningful for canonical finite operands (Case B carries E two bits lower).
static inline int32_t d128_qExp(D128 x) {
    return (int32_t)(ushr_64_64(x.bidHi64, D128_HI64_QEXP_SHIFT) & 0x3FFF) - D128_QEXP_BIAS;
}

static inline int64_t d128_qExpAndSignBit(D128 x) { return ushr_64_64(x.bidHi64, 49); }

// The quantum exponent of any finite x, canonical or not: Case A reads the field
// where it always is, Case B two bits lower. A non-canonical finite x is a zero at
// this exponent (IEEE 754-2019 Section 3.5.2).
static inline int32_t d128_qExpFinite(D128 x) {
    verify("", (ushr_64_64(x.bidHi64, 59) & 0xF) != 0xF);
    if ((ushr_64_64(x.bidHi64, 61) & 3) == 3) {
        return (int32_t)(ushr_64_64(x.bidHi64, 47) & 0x3FFF) - D128_QEXP_BIAS; // Case B
    }
    return d128_qExp(x);
}

// The raw words, as stored, and the coefficient's low word. Macros, not functions:
// an inline function call in an always-inline entry (d128_add_tte) changes the
// caller's block placement where the field access does not.
#define d128_rawLo64(x) ((x).bidLo64)
#define d128_rawHi64(x) ((x).bidHi64)
#define d128_coeffLo64(x) ((x).bidLo64)

// The coefficient's high bits, shifted to the top of the word: zero exactly when the
// coefficient fits one word (for finite x).
static inline int64_t d128_coeffHiBits(D128 x) {
    return (int64_t)((uint64_t)x.bidHi64 << (64 - D128_HI64_COEFF_BITS));
}

// The high word of a finite value, taken apart and put together, for kernels that
// hold high words rather than D128 values.
//
// d128_hi64QExp: its quantum exponent, as a 64-bit value so that exponent gaps
// stay 64-bit arithmetic.
static inline int64_t d128_hi64QExp(int64_t hi) {
    return (int64_t)(ushr_64_64(hi, D128_HI64_QEXP_SHIFT) & 0x3FFF) - D128_QEXP_BIAS;
}

// d128_hi64QExpBits: its exponent field, unsigned and without the sign: zero for
// the XOR of two high words of one exponent.
static inline uint64_t d128_hi64QExpBits(int64_t hi) { return ((uint64_t)hi << 1) >> (D128_HI64_QEXP_SHIFT + 1); }

// d128_hi64OfQExp: the exponent field for a finite qExp, to OR with a sign
// (D128_HI64_SIGN) and the coefficient's high bits.
static inline int64_t d128_hi64OfQExp(int64_t qExp) {
    return (int64_t)((uint64_t)(qExp + D128_QEXP_BIAS) << D128_HI64_QEXP_SHIFT);
}

// d128_hi64SpecialTerm: nonzero exactly when the high word is that of a special or
// of a Case B pattern (bits 62 and 61 set), which no fast path takes.
static inline uint64_t d128_hi64SpecialTerm(int64_t hi) {
    return (uint64_t)hi & ((uint64_t)hi << 1) & (UINT64_C(1) << 62);
}

// MARK: - The sign-and-exponent field (sae)
//
// sae is d128_qExpAndSignBit(x), the top 15 bits of the high word: [sign:1 |
// E:14], the sign in bit 14 and the biased exponent E = qExp + 6176 in bits 13..0.

// Nonzero exactly when the sae has the 11 prefix (bits 13 and 12 set): the specials
// and every Case B pattern, the set no fast path takes. Never reads the sign bit.
static inline int64_t d128_isSpecialTerm(int64_t sae) { return sae & (sae << 1) & 0x2000; }

static inline bool d128_isSpecial(D128 x) { return d128_isSpecialTerm(d128_qExpAndSignBit(x)) != 0; }

// The exponent part of an sae, with the sign dropped: E. Two finite saes have the
// same exponent exactly when saeExpOnly of their XOR is zero, and the difference of
// their saeExpOnly is the exponent gap.
static inline int64_t d128_saeExpOnly(int64_t sae) { return sae & 0x3FFF; }

// The sae with its sign flipped when flip is set.
static inline int64_t d128_saeFlipSign(int64_t sae, bool flip) { return sae ^ ((int64_t)((flip) ? 1 : 0) << 14); }

// qExp + 3072: in 0..4095 exactly when qExp is in -3072..1023, the window in which
// a product or quotient exponent cannot leave the finite range. Above 4095 (as a
// 64-bit unsigned value) for every other finite qExp and every special and Case B
// pattern (whose E reads as 12288 or more).
static inline int64_t d128_qExpWindowOffset(int64_t sae) { return (sae & 0x3FFF) - (D128_QEXP_BIAS - 3072); }

// The coefficient as a U128.
static inline U128 d128_u128(D128 x) {
    return fromLoHi_128_64x64(x.bidLo64, d128_hi49(x));
}

// MARK: - Lengths and scientific exponent

static inline int d128_bitLen(D128 x) { return bitLen_int_128(x.bidLo64, d128_hi49(x)); }

static inline int d128_digitLen(D128 x) { return digitLen_int_128(x.bidLo64, d128_hi49(x)); }

int d128_sciExp(D128 x);

// MARK: - Predicates

static inline bool d128_isNegative(D128 x) { return d128_signFlag(x); }

// Whether `x` is infinite or NaN.
static inline bool d128_isNonFinite(D128 x) { return (ushr_64_64(x.bidHi64, 59) & 0xF) == 0xF; }

// Whether x is finite: Case A or Case B.
static inline bool d128_isFinite(D128 x) { return (ushr_64_64(x.bidHi64, 59) & 0xF) != 0xF; }

static inline bool d128_isFIN(D128 x) { return (ushr_64_64(x.bidHi64, 59) & 0xF) != 0xF; }

// Whether `x` is zero: a finite value whose coefficient is zero, or a non-canonical
// finite pattern (Case B, or Case A with a coefficient of 10^34 or more), which
// IEEE 754-2019 Section 3.5.2 reads as zero. Specials are never zero.
static inline bool d128_isZER(D128 x) {
    if (d128_isSpecialTerm(d128_qExpAndSignBit(x)) != 0) {
        return d128_isFinite(x); // the 11 prefix: Case B is a zero, specials are not
    }
    int64_t hi49 = d128_hi49(x);
    if ((hi49 | x.bidLo64) == 0) {
        return true;
    }
    return !isLt_pow10_34_bool_128(x.bidLo64, hi49);
}

static inline bool d128_isNotZER(D128 x) { return !d128_isZER(x); }

static inline bool d128_isFNZ(D128 x) { return d128_isFinite(x) && !d128_isZER(x); }

static inline bool d128_isINF(D128 x) { return (ushr_64_64(x.bidHi64, 58) & 0x1F) == 0x1E; }

static inline bool d128_isNAN(D128 x) { return (ushr_64_64(x.bidHi64, 58) & 0x1F) == 0x1F; }

static inline bool d128_isNotNAN(D128 x) { return (ushr_64_64(x.bidHi64, 58) & 0x1F) != 0x1F; }

static inline bool d128_isQNAN(D128 x) { return (ushr_64_64(x.bidHi64, 57) & 0x3F) == 0x3E; }

static inline bool d128_isSNAN(D128 x) { return (ushr_64_64(x.bidHi64, 57) & 0x3F) == 0x3F; }

static inline bool d128_isNotSNAN(D128 x) { return (ushr_64_64(x.bidHi64, 57) & 0x3F) != 0x3F; }

bool d128_isSubnormal(D128 x);
bool d128_isNormal(D128 x);
// Whether x is a finite value in its canonical encoding (IEEE 754-2019 Section
// 3.5.2): Case A with a coefficient below 10^34. The operand test of every fast
// path, which takes nothing else.
//
// Short-circuit for one operand: the special test and the high-word compare
// usually decide it, without building all of 10^34.
static inline bool d128_isFiniteCanonical(D128 x) {
    uint64_t h = (uint64_t)x.bidHi64;
    uint64_t c1 = h & (uint64_t)D128_HI64_COEFF_MASK;
    return ((h >> 61) & 3) != 3
        && (c1 < (uint64_t)pow10_128_dw1(34)
            || (c1 == (uint64_t)pow10_128_dw1(34) && (uint64_t)x.bidLo64 < (uint64_t)pow10_128_dw0(34)));
}

// The same test as a 0/1 word, branch-free, for the tests of several operands
// below, which are then a single branch: the special-or-Case-B test (bits 62 and 61
// both set) and the coefficient compare (the borrow of coefficient - 10^34) are
// combined with `&`. A chain of short-circuit branches there made LLVM rate the
// code after a gate as cold and stop inlining helpers in it (cold call-site
// threshold 45 instead of 225).
static inline uint64_t d128_isFiniteCanonicalBit(D128 x) {
    uint64_t h = (uint64_t)x.bidHi64;
    uint64_t c1 = h & (uint64_t)D128_HI64_COEFF_MASK;
    uint64_t z;
    uint64_t below = subBorrow64(subBorrow64(0, (uint64_t)x.bidLo64, (uint64_t)pow10_128_dw0(34), &z), c1,
                                 (uint64_t)pow10_128_dw1(34), &z);
    return ~((h & (h << 1)) >> 62) & below;
}

// Whether x and y are both finite in their canonical encodings (one branch).
static inline bool d128_bothFiniteCanonical(D128 x, D128 y) {
    return (d128_isFiniteCanonicalBit(x) & d128_isFiniteCanonicalBit(y)) != 0;
}

// Whether x and y are both finite in their canonical encodings, short-circuit: for
// the add/subtract _rest_tte gates, where the branch-free test measured slower
// (add/sub SQ, OQ and FQ _tte rows, this Mac).
static inline bool d128_bothFiniteCanonicalShortCircuit(D128 x, D128 y) {
    return d128_isFiniteCanonical(x) && d128_isFiniteCanonical(y);
}

// Whether x, y and z are all finite in their canonical encodings (one branch).
static inline bool d128_allFiniteCanonical3(D128 x, D128 y, D128 z) {
    return (d128_isFiniteCanonicalBit(x) & d128_isFiniteCanonicalBit(y) & d128_isFiniteCanonicalBit(z)) != 0;
}

// Whether x is zero, for an x already known to be canonical finite (after a D8 gate
// or a fast path's d128_isFiniteCanonical): its coefficient bits are all zero. One
// test, where d128_isZER also classifies specials and non-canonical patterns.
static inline bool d128_isZERGivenFiniteCanonical(D128 x) {
    verify("", d128_isFiniteCanonical(x));
    return ((uint64_t)d128_hi49(x) | (uint64_t)x.bidLo64) == 0;
}

// Whether a value that is not a canonical finite is a canonical encoding: an
// infinity with G5..G16 and T zero, or a NaN with G6..G16 zero and a payload
// below 10^33. Out of line: it is reached only by specials and non-canonical
// patterns.
bool d128_isCanonicalNonFinite(D128 x);

// Whether x is a canonical encoding (IEEE 754-2019 Section 3.5.2).
static inline bool d128_isCanonical(D128 x) { return d128_isFiniteCanonical(x) || d128_isCanonicalNonFinite(x); }

// x with a non-canonical encoding replaced by the canonical encoding of the same
// data (IEEE 754-2019 Section 3.5.2): an oversized coefficient reads as a zero at
// its quantum, an infinity drops its trailing bits, a NaN keeps its sign and
// signaling bit and its payload when that is below 10^33 (else 0). Out of line, as
// the slow paths' entry gates reach it only for non-canonical operands.
D128 d128_canonicalized(D128 x);

// The slow-path entry gate (D8, c-bid-migration-workorder.md). An operation's
// slow path tests its operands with d128_isFiniteCanonical at entry, and the
// finite canonical operands go on with no further classification. Otherwise, in a
// cold block, every operand is replaced by its canonical encoding (out of line);
// if they are now all finite (a non-canonical pattern is a zero), the entry is
// called again, which they then pass (one level, no loop); if not, `specials` runs:
// a statement that handles the canonical specials, typically a return, or
// D128_SPECIALS_IN_BODY to go on into the body, whose own tests take them. No
// flags are raised. `again` is the call of the entry itself.
#define D128_SPECIALS_IN_BODY ((void)0)
#define D128_CANONICAL_ENTRY1(x, again, specials)                                                             \
    do {                                                                                                     \
        if (PRIM_UNLIKELY(!d128_isFiniteCanonical(x))) {                                                     \
            (x) = d128_canonicalized(x);                                                                     \
            if (d128_isFiniteCanonical(x)) {                                                                 \
                return again;                                                                                \
            }                                                                                                \
            specials;                                                                                        \
        }                                                                                                    \
    } while (0)
#define D128_CANONICAL_ENTRY2(x, y, again, specials)                                                          \
    do {                                                                                                     \
        if (PRIM_UNLIKELY(!d128_bothFiniteCanonical(x, y))) {                                                \
            (x) = d128_canonicalized(x);                                                                     \
            (y) = d128_canonicalized(y);                                                                     \
            if (d128_bothFiniteCanonical(x, y)) {                                                            \
                return again;                                                                                \
            }                                                                                                \
            specials;                                                                                        \
        }                                                                                                    \
    } while (0)
#define D128_CANONICAL_ENTRY3(x, y, z, again, specials)                                                       \
    do {                                                                                                     \
        if (PRIM_UNLIKELY(!d128_allFiniteCanonical3(x, y, z))) {                                           \
            (x) = d128_canonicalized(x);                                                                     \
            (y) = d128_canonicalized(y);                                                                     \
            (z) = d128_canonicalized(z);                                                                     \
            if (d128_allFiniteCanonical3(x, y, z)) {                                                         \
                return again;                                                                                \
            }                                                                                                \
            specials;                                                                                        \
        }                                                                                                    \
    } while (0)

static inline bool d128_bothFinite(D128 x, D128 y) { return d128_isFIN(x) && d128_isFIN(y); }

// IEEE 754-2019 Section 5.7.2 class codes (matching Intel bid128_class 0-9).
enum {
    CLASS_SIGNALING_NAN = 0,
    CLASS_QUIET_NAN = 1,
    CLASS_NEGATIVE_INFINITY = 2,
    CLASS_NEGATIVE_NORMAL = 3,
    CLASS_NEGATIVE_SUBNORMAL = 4,
    CLASS_NEGATIVE_ZERO = 5,
    CLASS_POSITIVE_ZERO = 6,
    CLASS_POSITIVE_SUBNORMAL = 7,
    CLASS_POSITIVE_NORMAL = 8,
    CLASS_POSITIVE_INFINITY = 9
};

int d128_ieeeClass(D128 x);

// MARK: - Non-finite factories and constants

D128 d128_infinity(bool sign);
D128 d128_nan_64x64(bool sign, bool signaling, int64_t payloadDw0, int64_t payloadDw1);
U128 d128_nanPayload(D128 x);

static inline D128 d128_quieted(D128 x) {
    verify("", d128_isNAN(x));
    D128 d = {.bidLo64 = x.bidLo64, .bidHi64 = x.bidHi64 & ~(INT64_C(1) << 57)};
    return d;
}

// The canonical non-finite constants. Defined in D128.c and machine-checked
// against the runtime factories in the tests (the regime forbids assuming a
// hand-written bit pattern, §7).
extern const D128 D128_QNAN0;
extern const D128 D128_SNAN0;
extern const D128 D128_POS_INFINITY;
extern const D128 D128_NEG_INFINITY;

// MARK: - Finite factories

D128 d128_zero(bool sign, int32_t qExp);
D128 decimalFNZ_128(bool sign, int32_t qExp, U128 coeff);
D128 decimalFNZ_64x64(bool sign, int32_t qExp, int64_t dw0, int64_t dw1);

// MARK: - Equality and integer conversions

static inline bool d128_bitwiseEQ(D128 x, D128 y) {
    return (x.bidLo64 == y.bidLo64) && (x.bidHi64 == y.bidHi64);
}

static inline D128 d128_fromInt64(int64_t n) {
    int64_t mask = n >> 63;
    int64_t absv = (n ^ mask) - mask;
    int64_t signBit = mask & D128_HI64_SIGN;
    D128 d = {.bidLo64 = absv, .bidHi64 = signBit | ((int64_t)D128_QEXP_BIAS << D128_HI64_QEXP_SHIFT)};
    return d;
}

static inline D128 d128_fromUInt64(uint64_t u) {
    D128 d = {.bidLo64 = (int64_t)u, .bidHi64 = (int64_t)D128_QEXP_BIAS << D128_HI64_QEXP_SHIFT};
    return d;
}

#endif

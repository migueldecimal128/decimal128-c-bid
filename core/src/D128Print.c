// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "D128Print.h"

#include "Ascii4Digits.h"       // ascii4Digits
#include "CalcBitLenDigitLen.h" // digitLen_int_128, digitLen_int_32
#include "Compiler.h"           // PRIM_NOINLINE
#include "D128Constants.h"      // ascii_*
#include "IntegerParsePrint.h"  // renderU128
#include "PrimitiveTables.h"    // pow10_128_dw0
#include "Tier0.h"              // umulHi_64_64x64
#include "U128Arith.h"          // isZero_bool_128, cmp_int_128x128
#include "Verify.h"

#include <string.h> // memcpy (lane store)

static int renderDecimalFull(D128 x, int formatStyle, char *out);
static int toNonFiniteString(D128 x, uint8_t *ascii);
static int toFiniteString(bool sign, int qExp, U128 u128, int formatStyle, uint8_t *ascii);
static int toIntegerString(bool sign, U128 u128, uint8_t *ascii);
static int toDecimalPointString(bool sign, int qExp, U128 u128, int digitLen, uint8_t *ascii);
static int toExponentialString(bool sign, int eExp, U128 u128, int digitLen,
                               uint8_t *ascii);
static int toEngineeringString(bool sign, int eExp, U128 u128, int digitLen,
                               uint8_t *ascii);
static int toCoefficientQExpString(bool sign, int qExp, U128 u128, int digitLen, uint8_t *ascii);
static int toIntelLibbidString(bool sign, int qExp, U128 u128, int digitLen, uint8_t *ascii);
static int toIntelLibbidNonFinite(D128 x, uint8_t *ascii);

static int imax(int a, int b) { return (a > b) ? a : b; }
static int imin(int a, int b) { return (a < b) ? a : b; }

static const char *const SPECIAL_VALUE_STRINGS[6] = {
    "Infinity", "-Infinity", "NaN", "-NaN", "sNaN", "-sNaN",
};

// FORMAT_INTEL_LIBBID's non-finite values: a sign always, and no payload.
static const char *const INTEL_LIBBID_SPECIAL_STRINGS[6] = {
    "+Inf", "-Inf", "+NaN", "-NaN", "+SNaN", "-SNaN",
};

static const char *const SMALL_INTEGER_STRINGS[32] = {
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15",
    "-0", "-1", "-2", "-3", "-4", "-5", "-6", "-7", "-8", "-9", "-10", "-11", "-12", "-13", "-14", "-15",
};

#define MIN_PLAIN_EXPONENT (-6)
#define SMALL_INTEGER_MAXX_POW2 4
#define SMALL_INTEGER_MAXX (INT64_C(1) << SMALL_INTEGER_MAXX_POW2)
#define SMALL_INTEGER_BCE ((1 << (SMALL_INTEGER_MAXX_POW2 + 1)) - 1)


// Copy a NUL-terminated literal into ascii; returns its length.
static int copyLiteral(uint8_t *ascii, const char *s) {
    int n = 0;
    while (s[n] != '\0') {
        ascii[n] = (uint8_t)s[n];
        n += 1;
    }
    return n;
}

// ---- 64-bit coefficient fast path ----
//
// Plain output (an integer, or digits with a decimal point and no exponent) of a finite
// value whose coefficient fits in 64 bits (at most 20 digits) is written straight into
// `out` with 8-byte word stores. The coefficient becomes up to three 8-digit lanes held
// in registers: l0 (top, at most 4 digits), l1, l2 (low 8 digits), read as a
// 24-character, zero-padded digit string. A lane is one 64-bit word whose bytes are
// ASCII digits, first digit in the low byte. Any 8-character window of the digit
// string is a funnel shift across two lanes, so nothing is read back from memory. Each
// store may write up to 7 bytes past the characters it owns; the next store or the NUL
// overwrites them. The furthest byte written is out[31], inside the 64-byte `out`
// contract. Everything else goes to renderDecimalFull.

#define LANE_DIGIT_ZEROS UINT64_C(0x3030303030303030)
#define LANE_ZERO_POINT_ZEROS UINT64_C(0x3030303030302E30) // "0.000000"
#define M_U64_DIV_1E4_LANE UINT64_C(0x346DC5D63886594B)
#define M_U64_DIV_1E8_LANE UINT64_C(0xABCC77118461CEFD)
#define U64_1E8 UINT64_C(100000000)

// Writes the 8 bytes of `lane` to p[0..7], low byte first, on any host byte order.
static inline void storeLane(char *p, uint64_t lane) {
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
    lane = __builtin_bswap64(lane);
#endif
    memcpy(p, &lane, 8);
}

// v < 1e8 -> its 8 decimal digits as one lane: v / 1e4 by multiply-high, then one
// D128_ASCII_4_DIGIT_TABLE entry for each half.
static inline uint64_t ascii8Digits(uint64_t v) {
    uint64_t hi = (uint64_t)umulHi_64_64x64((int64_t)v, (int64_t)M_U64_DIV_1E4_LANE) >> 11;
    return (uint64_t)ascii4Digits(hi) | ((uint64_t)ascii4Digits(v - hi * 10000) << 32);
}

typedef struct {
    uint64_t l0;
    uint64_t l1;
    uint64_t l2;
} Lanes64;

// Builds only the lanes `u` needs: one below 1e8, two below 1e16, else three.
static inline Lanes64 u64ToLanes(uint64_t u) {
    Lanes64 r = { 0, 0, 0 };
    if (u < U64_1E8) {
        r.l2 = ascii8Digits(u);
    } else if (u < U64_1E8 * U64_1E8) {
        uint64_t q1 = (uint64_t)umulHi_64_64x64((int64_t)u, (int64_t)M_U64_DIV_1E8_LANE) >> 26;
        r.l2 = ascii8Digits(u - q1 * U64_1E8);
        r.l1 = ascii8Digits(q1);
    } else {
        uint64_t q1 = (uint64_t)umulHi_64_64x64((int64_t)u, (int64_t)M_U64_DIV_1E8_LANE) >> 26;
        r.l2 = ascii8Digits(u - q1 * U64_1E8);
        uint64_t q2 = (uint64_t)umulHi_64_64x64((int64_t)q1, (int64_t)M_U64_DIV_1E8_LANE) >> 26;
        r.l1 = ascii8Digits(q1 - q2 * U64_1E8);
        r.l0 = ascii8Digits(q2);
    }
    return r;
}

// The 8 characters starting at position p (0..23) of the 24-character digit string.
static inline uint64_t laneWindow(Lanes64 lanes, int p) {
    int k = p >> 3;
    int r = (p & 7) << 3;
    uint64_t a = (k == 0) ? lanes.l0 : ((k == 1) ? lanes.l1 : lanes.l2);
    uint64_t b = (k == 0) ? lanes.l1 : ((k == 1) ? lanes.l2 : 0);
    return (a >> r) | ((b << (56 - r)) << 8);
}

// Integer output of coefficient u (sign length s): writes out and the NUL, returns the length.
static int renderIntegerU64(int s, uint64_t u, char *out) {
    int n = digitLen_int_128((int64_t)u, 0);
    if (n == 0) {
        n = 1;
    }
    Lanes64 lanes = u64ToLanes(u);
    int p = 24 - n;
    int j = 0;
    while (j < n) {
        storeLane(out + s + j, laneWindow(lanes, p + j));
        j += 8;
    }
    out[s + n] = '\0';
    return s + n;
}

// Decimal-point output of an n-digit coefficient u with f digits after the point
// (f - n <= 5; f <= 6 when n is 0): writes out and the NUL, returns the length.
static int renderDecimalU64(int s, uint64_t u, int n, int f, char *out) {
    Lanes64 lanes = u64ToLanes(u);
    int p = 24 - n;
    if (n > f) {
        int ip = n - f;
        int j = 0;
        while (j < ip) {
            storeLane(out + s + j, laneWindow(lanes, p + j));
            j += 8;
        }
        out[s + ip] = (char)ascii_dot;
        int at = s + ip + 1;
        j = 0;
        while (j < f) {
            storeLane(out + at + j, laneWindow(lanes, p + ip + j));
            j += 8;
        }
        out[s + n + 1] = '\0';
        return s + n + 1;
    }
    // "0." then f - n zeros, then the n digits: one prefix word, digits stored over its tail.
    storeLane(out + s, LANE_ZERO_POINT_ZEROS);
    int at = s + 2 + (f - n);
    int j = 0;
    while (j < n) {
        storeLane(out + at + j, laneWindow(lanes, p + j));
        j += 8;
    }
    out[s + 2 + f] = '\0';
    return s + 2 + f;
}

// ---- 8-digit path: coefficient below 10^8, qExp from -6 to 0 ----
//
// Every style d128_format takes it for writes these values in plain notation: the
// digits, with a point inside them or after "0." and zeros. The layout is decimal128-go's
// and go-decimal's putShort128, and no branch depends on the value. ascii8Digits gives
// all eight digits as ASCII digits, zeros on the left, the last in the top byte. Two
// overlapping 8-byte stores write the result. The first, at out + s, is the shown digits,
// contiguous: the lane shifted down past the digits not shown. The second, at the point's
// place, is the point followed by the f digits after it (the lane's top f bytes), and
// writes those digits again one byte to the right. With f = 0 the point lands where the
// NUL then goes. The sign, at out[0], only moves where the stores land. The bytes past the
// result are scratch inside the 64 bytes out must hold (the furthest is out[16]). The
// masks on the shift counts change no value.
//
// This replaced building the result in one register (the digits after the point moved up
// a byte by masks, the point ORed in, and a byte store for the last digit when the point
// pushed it off the word), 2.6 -> 2.2 ns on the 8-digit rows; that had replaced
// exact-length stores with a scratch buffer, 4.1 -> 2.6 ns (M3 Pro).

// Writes the 4 bytes of `w` to p[0..3], low byte first, on any host byte order.
static inline void storeFour(char *p, uint32_t w) {
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
    w = __builtin_bswap32(w);
#endif
    memcpy(p, &w, 4);
}

// Plain output of c < 10^8 with f = -qExp (0..6) digits after the point, after a sign
// of length s (0 or 1): writes out and the NUL, returns the length.
static inline int renderDecimal8Digits(unsigned s, unsigned f, uint64_t c, char *out) {
    uint64_t w = ascii8Digits(c);
    uint64_t c1 = c | 1;
    unsigned t = (unsigned)(64 - clz_int_64((int64_t)c1)) * 1233 >> 12;
    unsigned n = t + (c1 >= (uint64_t)pow10_128_dw0((int)t)); // digits, 1 for zero
    // Digits shown: the significant ones, and zeros up to the units place when the point
    // is to the left of them (0.05, 0.00).
    unsigned shown = (n > f + 1) ? n : f + 1;
    unsigned dot = (f + 7) >> 3; // points in the output: 1 if f is not zero
    unsigned total = shown + dot;

    // Digits: the shown ones, contiguous, from the bottom byte. Point: the point, then
    // the f digits after it (the lane's top f bytes), stored over the digits from the
    // point's place on. With f = 0 the point lands where the NUL goes.
    uint64_t digits = w >> ((8 * (8 - shown)) & 63);
    uint64_t point = ((w >> ((8 * (8 - f)) & 63)) << 8) | (uint64_t)ascii_dot;
    unsigned before = shown - f;

    out[0] = (char)ascii_minus; // overwritten by the first digit unless the sign is set
    storeLane(out + s, digits);
    storeLane(out + s + before, point);
    out[s + total] = '\0';
    return (int)(s + total);
}

// ---- 16-digit integer path: coefficient from 10^8 to below 10^16, qExp 0 ----
//
// Every style d128_format takes it for writes these integers in plain notation. The
// coefficient splits into hi = c / 10^8 (1 to 8 digits, by multiply-high) and lo, its
// last eight digits; ascii8Digits gives each as one lane of eight ASCII digits. The hi
// lane, shifted down past its leading zeros, is stored at out + s; the lo lane, always
// eight digits, is stored right after hi's digits, over the zero bytes the first store
// left past them. Two 8-byte stores and the NUL; no branch depends on the value. The
// bytes written stay inside the 64 bytes out must hold: the NUL, the last, is at most
// out[17].

#define U64_1E16 (U64_1E8 * U64_1E8) // 10^16

// Integer output of 10^8 <= c < 10^16 after a sign of length s (0 or 1): writes out
// and the NUL, returns the length.
static inline int renderInteger16Digits(unsigned s, uint64_t c, char *out) {
    uint64_t hi = (uint64_t)umulHi_64_64x64((int64_t)c, (int64_t)M_U64_DIV_1E8_LANE) >> 26;
    uint64_t lo = c - hi * U64_1E8;
    unsigned t = (unsigned)(64 - clz_int_64((int64_t)hi)) * 1233 >> 12;
    unsigned nh = t + (hi >= (uint64_t)pow10_128_dw0((int)t)); // hi's digits, 1 to 8
    out[0] = (char)ascii_minus; // overwritten by the first digit unless the sign is set
    storeLane(out + s, ascii8Digits(hi) >> ((8 * (8 - nh)) & 63));
    storeLane(out + s + nh, ascii8Digits(lo));
    out[s + nh + 8] = '\0';
    return (int)(s + nh + 8);
}

// d128_format's paths past the 8-digit and 16-digit integer paths, in their own frame:
// d128_format reaches them by a tail call, so the two digit paths do not set up the
// frame (and save the registers) that these need.
static PRIM_NOINLINE int renderDecimalGeneral(D128 x, int formatStyle, char *out);

int d128_format(D128 x, int formatStyle, char *out) {
    // No finite-canonical test: both fast-path tests reject every other encoding. An
    // infinity or NaN (G0..G3 == 1111) and a Case B value (G0 G1 == 11) read a qExp
    // field of 6112 or more, above both ranges; a non-canonical Case A value has a
    // coefficient of 10^34 or more, so c.dw1 is not zero.
    if (formatStyle == FORMAT_AUTO || formatStyle == FORMAT_ENGINEERING) {
        U128 c = d128_u128(x);
        int qExp = d128_qExp(x);
        if (c.dw1 == 0 && (uint64_t)c.dw0 < U64_1E8 &&
            (unsigned)(qExp - MIN_PLAIN_EXPONENT) <= (unsigned)-MIN_PLAIN_EXPONENT) {
            unsigned s = (d128_signFlag(x)) ? 1 : 0;
            return renderDecimal8Digits(s, (unsigned)-qExp, (uint64_t)c.dw0, out);
        }
        if (c.dw1 == 0 && qExp == 0 && (uint64_t)c.dw0 < U64_1E16) {
            unsigned s = (d128_signFlag(x)) ? 1 : 0;
            return renderInteger16Digits(s, (uint64_t)c.dw0, out);
        }
    }
    return renderDecimalGeneral(x, formatStyle, out);
}

static PRIM_NOINLINE int renderDecimalGeneral(D128 x, int formatStyle, char *out) {
    D128_CANONICAL_ENTRY1(x, renderDecimalGeneral(x, formatStyle, out), D128_SPECIALS_IN_BODY);
    if ((formatStyle == FORMAT_AUTO || formatStyle == FORMAT_ENGINEERING) && d128_isFinite(x)) {
        U128 c = d128_u128(x);
        if (c.dw1 == 0) {
            int s = (d128_signFlag(x)) ? 1 : 0;
            int qExp = d128_qExp(x);
            out[0] = (char)ascii_minus;
            if (qExp == 0) {
                return renderIntegerU64(s, (uint64_t)c.dw0, out);
            }
            int n = digitLen_int_128(c.dw0, 0);
            int eExp = qExp + ((n == 0) ? 0 : n - 1);
            if (qExp < 0 && eExp >= MIN_PLAIN_EXPONENT) {
                return renderDecimalU64(s, (uint64_t)c.dw0, n, -qExp, out);
            }
        }
    }
    return renderDecimalFull(x, formatStyle, out);
}

static PRIM_NOINLINE int renderDecimalFull(D128 x, int formatStyle, char *out) {
    uint8_t ascii[64];
    // A minus sign is always written at index 0; routines overwrite it for
    // non-negative values.
    ascii[0] = ascii_minus;
    int len;
    if (d128_isFinite(x)) {
        len = toFiniteString(d128_signFlag(x), d128_qExp(x), d128_u128(x), formatStyle, ascii);
    } else if (formatStyle == FORMAT_INTEL_LIBBID) {
        len = toIntelLibbidNonFinite(x, ascii);
    } else {
        len = toNonFiniteString(x, ascii);
    }
    int i = 0;
    while (i < len) {
        out[i] = (char)ascii[i];
        i += 1;
    }
    out[len] = '\0';
    return len;
}

static int toNonFiniteString(D128 x, uint8_t *ascii) {
    int signBit = d128_signBit(x);
    if (d128_isInfinite(x)) {
        return copyLiteral(ascii, SPECIAL_VALUE_STRINGS[signBit]);
    }
    int snanBit = (d128_isNotSignaling(x)) ? 0 : 1;
    int nanIndex = 2 + (snanBit << 1);
    const char *nanStr = SPECIAL_VALUE_STRINGS[nanIndex + signBit];
    U128 nanPayload = d128_nanPayload(x);
    if (isZero_bool_128(nanPayload.dw0, nanPayload.dw1)) {
        return copyLiteral(ascii, nanStr);
    }

    int nanPrefLen = snanBit == (1) ? 4 : 3;
    int prefLen = signBit + nanPrefLen;
    int digitLen = digitLen_int_128(nanPayload.dw0, nanPayload.dw1);
    int totalLen = prefLen + digitLen;

    if (signBit == 1) {
        ascii[0] = ascii_minus;
    }
    int i = signBit;
    if (snanBit == 1) {
        ascii[i] = ascii_s;
        i += 1;
    }
    ascii[i] = ascii_N; i += 1;
    ascii[i] = ascii_a; i += 1;
    ascii[i] = ascii_N; i += 1;

    renderU128(digitLen, nanPayload, ascii, i);
    return totalLen;
}

static int toFiniteString(bool sign, int qExp, U128 u128, int formatStyle, uint8_t *ascii) {
    int digitLen = digitLen_int_128(u128.dw0, u128.dw1);
    int eExp = qExp + ((digitLen == 0) ? 0 : digitLen - 1);
    if (formatStyle == FORMAT_COEFFICIENT_QEXP) {
        return toCoefficientQExpString(sign, qExp, u128, digitLen, ascii);
    }
    if (formatStyle == FORMAT_INTEL_LIBBID) {
        return toIntelLibbidString(sign, qExp, u128, digitLen, ascii);
    }
    if (formatStyle != FORMAT_EXPONENTIAL) {
        if (qExp == 0) {
            return toIntegerString(sign, u128, ascii);
        }
        if (qExp < 0 && eExp >= MIN_PLAIN_EXPONENT) {
            return toDecimalPointString(sign, qExp, u128, digitLen, ascii);
        }
        if (formatStyle == FORMAT_ENGINEERING) {
            return toEngineeringString(sign, eExp, u128, digitLen, ascii);
        }
    }
    return toExponentialString(sign, eExp, u128, digitLen, ascii);
}

static int toIntegerString(bool sign, U128 u128, uint8_t *ascii) {
    int64_t signBit = (sign) ? 1 : 0;
    if (cmp_int_128x128(u128.dw0, u128.dw1, SMALL_INTEGER_MAXX, 0) < 0) {
        int64_t raw = (int64_t)((uint64_t)signBit << SMALL_INTEGER_MAXX_POW2) + u128.dw0;
        int i = (int)(raw & (int64_t)SMALL_INTEGER_BCE);
        return copyLiteral(ascii, SMALL_INTEGER_STRINGS[i]);
    }
    int digitLen = digitLen_int_128(u128.dw0, u128.dw1);
    int signLen = (int)signBit;
    if (sign) {
        ascii[0] = ascii_minus;
    }
    renderU128(digitLen, u128, ascii, signLen);
    return signLen + digitLen;
}

static int toDecimalPointString(bool sign, int qExp, U128 u128, int digitLen, uint8_t *ascii) {
    int digitsRightOfDecimal = -qExp;
    int leadingZeroCount = imax(1 + digitsRightOfDecimal - digitLen, 0);
    int signLen = (sign) ? 1 : 0;
    int decimalPointLen = 1;
    int totalLen = signLen + leadingZeroCount + decimalPointLen + digitLen;
    if (sign) {
        ascii[0] = ascii_minus;
    }
    
    if (leadingZeroCount > 0) {
        ascii[signLen] = ascii_0;
        ascii[signLen + 1] = ascii_dot;
        int idx = signLen + 2;
        while (idx < signLen + leadingZeroCount + 1) {
            ascii[idx] = ascii_0;
            idx += 1;
        }
        renderU128(digitLen, u128, ascii, signLen + leadingZeroCount + 1);
        return totalLen;
    }
    
    renderU128(digitLen, u128, ascii, signLen);
    int iDot = totalLen - digitsRightOfDecimal - 1;
    int i = totalLen - 1;
    while (i > iDot) {
        ascii[i] = ascii[i - 1];
        i -= 1;
    }
    ascii[iDot] = ascii_dot;
    return totalLen;
}

// Writes the n digits (1 to 4) of an exponent magnitude e < 10^4 to p[0..n-1]: one
// D128_ASCII_4_DIGIT_TABLE entry, its leading zeros shifted out, in one 4-byte store. The
// store's last 4 - n bytes land past the digits; every caller writes the exponent
// last, at the end of the string, into renderDecimalFull's 64-byte buffer (the longest
// string is 42 bytes), so they are inside it and never read.
static inline void renderExponentDigits(uint8_t *p, int e, int n) {
    verify("", e < 10000 && n >= 1 && n <= 4);
    storeFour((char *)p, ascii4Digits((uint64_t)e) >> (8 * (4 - n)));
}

static int toExponentialString(bool sign, int eExp, U128 u128, int digitLen,
                               uint8_t *ascii) {
    int eExpMask = eExp >> 31;
    int eExpAbs = (eExp ^ eExpMask) - eExpMask;
    int signLen = (sign) ? 1 : 0;
    int decimalPointLen = (digitLen > 1) ? 1 : 0;
    int printedDigitLen = imax(digitLen, 1);
    int expELen = 1;
    int expSignLen = 1;
    uint8_t expSignByte = (eExp < 0) ? ascii_minus : ascii_plus;
    int expDigitLen = imax(digitLen_int_32(eExpAbs), 1);
    int totalLen = signLen + decimalPointLen + printedDigitLen + expELen + expSignLen + expDigitLen;
    if (sign) {
        ascii[0] = ascii_minus;
    }
    renderU128(printedDigitLen, u128, ascii, signLen + decimalPointLen);
    if (decimalPointLen > 0) {
        ascii[signLen] = ascii[signLen + 1];
        ascii[signLen + 1] = ascii_dot;
    }
    int iE = signLen + decimalPointLen + printedDigitLen;
    ascii[iE] = ascii_E;
    ascii[iE + 1] = expSignByte;
    renderExponentDigits(ascii + totalLen - expDigitLen, eExpAbs, expDigitLen);
    return totalLen;
}

static int toEngineeringString(bool sign, int eExp, U128 u128, int digitLen,
                               uint8_t *ascii) {
    int signLen = (sign) ? 1 : 0;
    bool isZero = digitLen == 0;
    int zerExpAdjustment = 0;
    int fnzExpAdjustment = 0;
    if (isZero) {
        zerExpAdjustment = (3 - ((eExp % 3) + 3) % 3) % 3;
    } else {
        fnzExpAdjustment = ((eExp >= 0) ? eExp : ((eExp % 3) + 3)) % 3;
    }
    int adjustedExp = eExp + zerExpAdjustment - fnzExpAdjustment;
    int adjustedExpMask = adjustedExp >> 31;
    int adjustedExpAbs = (adjustedExp ^ adjustedExpMask) - adjustedExpMask;
    uint8_t expSign = (adjustedExp < 0) ? ascii_minus : ascii_plus;
    int expSignLen = 1;
    int expDigitLen = imax(digitLen_int_32(adjustedExpAbs), 1);
    int i;
    if (isZero) {
        i = signLen + 1 + ((zerExpAdjustment == 0) ? 0 : 1 + zerExpAdjustment);
    } else {
        int leftOfRadixPointCount = 1 + fnzExpAdjustment;
        int decimalPointLen = (digitLen > leftOfRadixPointCount) ? 1 : 0;
        int expAlignZeroCount = imin(imax(0, 1 + fnzExpAdjustment - digitLen), 2);
        i = signLen + decimalPointLen + digitLen + expAlignZeroCount;
    }

    int totalLen = i + ((adjustedExp == 0) ? 0 : 1 + expSignLen + expDigitLen);

    if (sign) {
        ascii[0] = ascii_minus;
    }
    if (isZero) {
        ascii[signLen] = ascii_0;
        if (zerExpAdjustment > 0) {
            ascii[signLen + 1] = ascii_dot;
            ascii[signLen + 2] = ascii_0;
            if (zerExpAdjustment > 1) {
                ascii[signLen + 3] = ascii_0;
            }
        }
    } else {
        int leftOfRadixPointCount = 1 + fnzExpAdjustment;
        int decimalPointLen = (digitLen > leftOfRadixPointCount) ? 1 : 0;
        int expAlignZeroCount = imin(imax(0, 1 + fnzExpAdjustment - digitLen), 2);

        renderU128(digitLen, u128, ascii, signLen + decimalPointLen);

        if (expAlignZeroCount >= 1) {
            int startZeroIdx = signLen + decimalPointLen + digitLen;
            if (expAlignZeroCount > 1) {
                ascii[startZeroIdx] = ascii_0;
                ascii[startZeroIdx + 1] = ascii_0;
            } else {
                ascii[startZeroIdx] = ascii_0;
            }
        } else if (digitLen > leftOfRadixPointCount) {
            int j = 0;
            while (j < leftOfRadixPointCount) {
                ascii[signLen + j] = ascii[signLen + j + 1];
                j += 1;
            }
            ascii[signLen + leftOfRadixPointCount] = ascii_dot;
        }
    }

    if (adjustedExp != 0) {
        ascii[i] = ascii_E;
        ascii[i + 1] = expSign;
        renderExponentDigits(ascii + i + 1 + expSignLen, adjustedExpAbs, expDigitLen);
    }
    return totalLen;
}

static int toCoefficientQExpString(bool sign, int qExp, U128 u128, int digitLen, uint8_t *ascii) {
    int signLen = (sign) ? 1 : 0;
    int qExpAbs = (qExp < 0) ? -qExp : qExp;
    int printedDigitLen = imax(digitLen, 1);
    int expELen = 1;
    int expSignLen = 1;
    uint8_t expSignByte = (qExp < 0) ? ascii_minus : ascii_plus;
    int expDigitLen = imax(digitLen_int_32(qExpAbs), 1);
    int totalLen = signLen + printedDigitLen + expELen + expSignLen + expDigitLen;
    if (sign) {
        ascii[0] = ascii_minus;
    }
    int i = signLen;
    renderU128(printedDigitLen, u128, ascii, signLen);
    i += printedDigitLen;
    ascii[i] = ascii_E;
    i += 1;
    ascii[i] = expSignByte;
    i += expSignLen;
    renderExponentDigits(ascii + i, qExpAbs, expDigitLen);
    i += expDigitLen;
    verify("", i == totalLen);
    return totalLen;
}

// FORMAT_INTEL_LIBBID, the text of Intel libbid's bid128_to_string: the coefficient and
// qExp form with a sign always, + or -.
static int toIntelLibbidString(bool sign, int qExp, U128 u128, int digitLen, uint8_t *ascii) {
    ascii[0] = (sign) ? ascii_minus : ascii_plus;
    return 1 + toCoefficientQExpString(false, qExp, u128, digitLen, ascii + 1);
}

// FORMAT_INTEL_LIBBID's infinities and NaNs: +Inf, -Inf, +NaN, -NaN, +SNaN, -SNaN. A NaN's
// payload is not shown, as bid128_to_string does not show it.
static int toIntelLibbidNonFinite(D128 x, uint8_t *ascii) {
    int signBit = d128_signBit(x);
    int index = (d128_isInfinite(x)) ? 0 : ((d128_isNotSignaling(x)) ? 2 : 4);
    return copyLiteral(ascii, INTEL_LIBBID_SPECIAL_STRINGS[index + signBit]);
}

// SPDX-License-Identifier: MIT
#include "MultiPrecisionElementary.h"

#include <math.h>   // ldexp
#include <stddef.h> // NULL
#include <string.h> // memcpy, memmove, memset

#include "Finalize.h"    // finalize_128_ctxnull
#include "FinalizeTte.h" // mul64, add64, sub64, bitLen_u64
#include "Residue.h"
#include "U128Arith.h"   // fromLoHi_128_64x64
#include "DivPow10WordReciprocal.h" // udiv128by64_pow10
#include "Native128.h"   // udiv128
#include "PrimitiveTables.h" // pow10_64
#include "Tier0.h"       // clz_int_64

// A port of Go's math/decimal multiple-precision arithmetic (internal/decimal
// mp.go) and of the parts of elementary.go that pown and compound use: the
// 128-bit integer helpers, the exact powers, the conversions between decimal
// and binary, the logarithm and the exponential, and the evaluation loop (Go's
// ziv). Function by function it follows Go, so that its results are Go's. The
// names here say what each thing does; each function's comment gives the Go
// name it ports, and the comments say where C differs.
//
// In C: Go's slices are a pointer and a length (MultiWordFloat). Go's arena
// takes words from the heap when its store runs out; decimal128-c uses no heap,
// so the store here is fixed (EVALUATION_STORE_WORDS words on the stack of
// evaluateWithRisingPrecision), and an evaluation stops doubling its precision
// before it would need more (see evaluateWithRisingPrecision). Go's shifts by
// 64 give zero and C's are undefined: shiftRightOrZero guards the one that can.

// MARK: - Words

// shiftRightOrZero is Go's shr.
static inline uint64_t shiftRightOrZero(uint64_t x, unsigned s) { return (s >= 64) ? 0 : x >> s; }
// leadingZeros64 is Go's lz64.
static inline int leadingZeros64(uint64_t x) { return clz_int_64((int64_t)x); }
// bitLength64 is Go's len64.
static inline int bitLength64(uint64_t x) { return 64 - leadingZeros64(x); }

// divide128By64 is Go's bits.Div64, for hi < d.
static inline uint64_t divide128By64(uint64_t hi, uint64_t lo, uint64_t d, uint64_t *rem) {
    return udiv128(hi, lo, d, rem);
}

// minInt is Go's built-in min or max.
static inline int minInt(int a, int b) { return (a < b) ? a : b; }
// maxInt is Go's built-in min or max.
static inline int maxInt(int a, int b) { return (a > b) ? a : b; }
// minInt64 is Go's built-in min or max.
static inline int64_t minInt64(int64_t a, int64_t b) { return (a < b) ? a : b; }
// maxInt64 is Go's built-in min or max.
static inline int64_t maxInt64(int64_t a, int64_t b) { return (a > b) ? a : b; }

// MARK: - Multi-word floats (Go's mpf) and the arena

// A MultiWordFloat (Go's mpf) is the number (-1)^negative * words *
// 2^binaryExponent, where words is the integer whose wordCount words, least
// significant first, are at words. A nonzero MultiWordFloat returned by a
// function here is normalized: the top bit of its last word is set. wordCount 0 is
// zero (Go's nil slice).
typedef struct {
    uint64_t *words;
    int wordCount;
    int binaryExponent;
    bool negative;
} MultiWordFloat;

static const MultiWordFloat MULTI_WORD_FLOAT_ZERO = {NULL, 0, 0, false};

// binaryExponentAbove (Go's top) returns the exponent of the power of two just above |x|.
static inline int binaryExponentAbove(MultiWordFloat x) { return x.binaryExponent + 64 * x.wordCount; }

// The words of one evaluation (Go's arena). overflowed is set when a request
// does not fit: the words handed out are then the store's first ones again,
// so that nothing is written outside it, and the evaluation's value is not
// used (evaluateWithRisingPrecision sizes its precisions to the store; this is the backstop).
typedef struct {
    uint64_t *words;
    int used, capacity;
    bool overflowed;
} WordArena;

// arenaTakeWords is Go's arenaWords.
static uint64_t *arenaTakeWords(WordArena *a, int k) {
    if (a->used + k > a->capacity) {
        a->overflowed = true;
        return a->words; // k is far below capacity: see evaluateWithRisingPrecision
    }
    uint64_t *w = a->words + a->used;
    a->used += k;
    return w;
}

// arenaTakeZeroedWords is Go's arenaZeros.
static uint64_t *arenaTakeZeroedWords(WordArena *a, int k) {
    uint64_t *w = arenaTakeWords(a, k);
    memset(w, 0, (size_t)k * sizeof(uint64_t));
    return w;
}

// arenaCurrentMark is Go's arenaMark.
static inline int arenaCurrentMark(WordArena *a) { return a->used; }
// arenaReleaseToMark is Go's arenaRelease.
static inline void arenaReleaseToMark(WordArena *a, int m) { a->used = m; }

// arenaReleaseKeeping (Go's ret) gives back the words handed out since m, and
// returns x in words of its own (x may be among those given back).
static MultiWordFloat arenaReleaseKeeping(WordArena *a, int m, MultiWordFloat x) {
    arenaReleaseToMark(a, m);
    if (x.wordCount == 0) {
        return x;
    }
    uint64_t *w = arenaTakeWords(a, x.wordCount);
    memmove(w, x.words, (size_t)x.wordCount * sizeof(uint64_t));
    x.words = w;
    return x;
}

// copyIntoSlot (Go's mpKeep) copies x, of at most the slot's words, into slot.
static MultiWordFloat copyIntoSlot(uint64_t *slot, MultiWordFloat x) {
    if (x.wordCount == 0) {
        return x;
    }
    memmove(slot, x.words, (size_t)x.wordCount * sizeof(uint64_t));
    x.words = slot;
    return x;
}

// normalizeIntoWords (Go's mpNormTo) sets m (n words), which must not overlap
// w, to the first n words of the integer w (l words), and returns (-1)^neg * w
// * 2^exp truncated to them.
static MultiWordFloat normalizeIntoWords(uint64_t *m, int n, const uint64_t *w, int l, int exp, bool neg) {
    while (l > 0 && w[l - 1] == 0) {
        l--;
    }
    if (l == 0) {
        return MULTI_WORD_FLOAT_ZERO;
    }
    unsigned lz = (unsigned)leadingZeros64(w[l - 1]);
    int d = l - n;
    if (d >= 0) {
        const uint64_t *s = w + d;
        if (lz == 0) {
            memcpy(m, s, (size_t)n * sizeof(uint64_t));
        } else {
            uint64_t lo = (d > 0) ? w[d - 1] : 0;
            for (int i = 0; i < n; i++) {
                uint64_t hi = s[i];
                m[i] = hi << lz | lo >> (64 - lz);
                lo = hi;
            }
        }
        return (MultiWordFloat){m, n, exp + 64 * d - (int)lz, neg};
    }
    for (int i = n - 1; i >= 0; i--) {
        int j = l - n + i;
        uint64_t hi = 0, lo = 0;
        if (j >= 0) {
            hi = w[j];
        }
        if (j >= 1) {
            lo = w[j - 1];
        }
        m[i] = hi << lz;
        if (lz != 0) {
            m[i] |= lo >> (64 - lz);
        }
    }
    return (MultiWordFloat){m, n, exp + 64 * (l - n) - (int)lz, neg};
}

// normalizeInArena is Go's mpNorm.
static MultiWordFloat normalizeInArena(WordArena *a, int n, const uint64_t *w, int l, int exp, bool neg) {
    return normalizeIntoWords(arenaTakeWords(a, n), n, w, l, exp, neg);
}

// floatFromWord is Go's mpWord.
static MultiWordFloat floatFromWord(WordArena *a, int n, uint64_t w) {
    if (w == 0) {
        return MULTI_WORD_FLOAT_ZERO;
    }
    uint64_t *m = arenaTakeZeroedWords(a, n);
    int lz = leadingZeros64(w);
    m[n - 1] = w << lz;
    return (MultiWordFloat){m, n, 64 * (1 - n) - lz, false};
}

// floatFromUnsigned128 is Go's mpInt.
static MultiWordFloat floatFromUnsigned128(WordArena *a, int n, uint64_t hi, uint64_t lo) {
    if (hi == 0) {
        return floatFromWord(a, n, lo);
    }
    uint64_t *m = arenaTakeZeroedWords(a, n);
    unsigned lz = (unsigned)leadingZeros64(hi);
    if (lz != 0) {
        hi = hi << lz | lo >> (64 - lz);
        lo = lo << lz;
    }
    m[n - 1] = hi;
    if (n >= 2) {
        m[n - 2] = lo;
    }
    return (MultiWordFloat){m, n, 64 * (2 - n) - (int)lz, false};
}

// negateFloat is Go's mpNeg.
static inline MultiWordFloat negateFloat(MultiWordFloat x) {
    x.negative = !x.negative;
    return x;
}

// scaleByPowerOfTwo is Go's mpShift.
static inline MultiWordFloat scaleByPowerOfTwo(MultiWordFloat x, int k) {
    if (x.wordCount != 0) {
        x.binaryExponent += k;
    }
    return x;
}

// MARK: - Three words

// topThreeWordsOfProduct (Go's top3) sets z to the first 192 bits of w, the
// product of two three-word numbers whose top bits are set, and returns how far
// it shifted them up.
static int topThreeWordsOfProduct(uint64_t z[3], const uint64_t w[6]) {
    unsigned s = (unsigned)(~w[5] >> 63);
    z[0] = w[3] << s | shiftRightOrZero(w[2], 64 - s);
    z[1] = w[4] << s | shiftRightOrZero(w[3], 64 - s);
    z[2] = w[5] << s | shiftRightOrZero(w[4], 64 - s);
    return (int)s;
}

// multiplyThreeWords is Go's mulWords3.
static void multiplyThreeWords(uint64_t w[6], const uint64_t x[3], const uint64_t y[3]) {
    uint64_t c, h0, l0, h1, l1, h2, l2;
    h0 = mul64(x[0], y[0], &l0);
    h1 = mul64(x[0], y[1], &l1);
    h2 = mul64(x[0], y[2], &l2);
    uint64_t w0 = l0;
    uint64_t w1 = add64(l1, h0, 0, &c);
    uint64_t w2 = add64(l2, h1, c, &c);
    uint64_t w3 = h2 + c;

    h0 = mul64(x[1], y[0], &l0);
    h1 = mul64(x[1], y[1], &l1);
    h2 = mul64(x[1], y[2], &l2);
    w1 = add64(w1, l0, 0, &c);
    w2 = add64(w2, l1, c, &c);
    w3 = add64(w3, l2, c, &c);
    uint64_t w4 = c;
    w2 = add64(w2, h0, 0, &c);
    w3 = add64(w3, h1, c, &c);
    w4 += h2 + c;

    h0 = mul64(x[2], y[0], &l0);
    h1 = mul64(x[2], y[1], &l1);
    h2 = mul64(x[2], y[2], &l2);
    w2 = add64(w2, l0, 0, &c);
    w3 = add64(w3, l1, c, &c);
    w4 = add64(w4, l2, c, &c);
    uint64_t w5 = c;
    w3 = add64(w3, h0, 0, &c);
    w4 = add64(w4, h1, c, &c);
    w5 += h2 + c;

    w[0] = w0;
    w[1] = w1;
    w[2] = w2;
    w[3] = w3;
    w[4] = w4;
    w[5] = w5;
}

// squareThreeWords is Go's sqrWords3.
static void squareThreeWords(uint64_t w[6], const uint64_t x[3]) {
    uint64_t c, c1, l02, l12;
    uint64_t h01 = mul64(x[0], x[1], &c1);
    uint64_t h02 = mul64(x[0], x[2], &l02);
    uint64_t h12 = mul64(x[1], x[2], &l12);
    uint64_t c2 = add64(h01, l02, 0, &c);
    uint64_t c3 = add64(h02, l12, c, &c);
    uint64_t c4 = h12 + c;

    uint64_t w0, l1, l2;
    uint64_t h0 = mul64(x[0], x[0], &w0);
    uint64_t h1 = mul64(x[1], x[1], &l1);
    uint64_t h2 = mul64(x[2], x[2], &l2);
    uint64_t w1 = add64(c1 << 1, h0, 0, &c);
    uint64_t w2 = add64(c2 << 1 | c1 >> 63, l1, c, &c);
    uint64_t w3 = add64(c3 << 1 | c2 >> 63, h1, c, &c);
    uint64_t w4 = add64(c4 << 1 | c3 >> 63, l2, c, &c);
    uint64_t w5 = (c4 >> 63) + h2 + c;

    w[0] = w0;
    w[1] = w1;
    w[2] = w2;
    w[3] = w3;
    w[4] = w4;
    w[5] = w5;
}

// powerOfThreeWords (Go's powWords3) sets r to b^u for u >= 1, b the three-word
// number b * 2^bexp with its top bit set, and returns r's exponent.
static int powerOfThreeWords(uint64_t r[3], const uint64_t b[3], int bexp, uint64_t u) {
    r[0] = b[0];
    r[1] = b[1];
    r[2] = b[2];
    int exp = bexp;
    uint64_t w[6];
    for (int i = bitLength64(u) - 2; i >= 0; i--) {
        squareThreeWords(w, r);
        exp = 2 * exp + 3 * 64 - topThreeWordsOfProduct(r, w);
        if (((u >> i) & 1) != 0) {
            multiplyThreeWords(w, r, b);
            exp += bexp + 3 * 64 - topThreeWordsOfProduct(r, w);
        }
    }
    return exp;
}

// MARK: - Arithmetic

// multiplyFloats is Go's mpMul.
static MultiWordFloat multiplyFloats(WordArena *a, int n, MultiWordFloat x, MultiWordFloat y) {
    if (x.wordCount == 0 || y.wordCount == 0) {
        return MULTI_WORD_FLOAT_ZERO;
    }
    uint64_t *r = arenaTakeWords(a, n);
    if (n == 3 && x.wordCount <= 3 && y.wordCount <= 3) {
        uint64_t xs[3] = {0, 0, 0}, ys[3] = {0, 0, 0}, w[6];
        memcpy(xs + 3 - x.wordCount, x.words, (size_t)x.wordCount * sizeof(uint64_t));
        memcpy(ys + 3 - y.wordCount, y.words, (size_t)y.wordCount * sizeof(uint64_t));
        multiplyThreeWords(w, xs, ys);
        int exp = x.binaryExponent + y.binaryExponent + 64 * (x.wordCount + y.wordCount - 3);
        return (MultiWordFloat){r, 3, exp - topThreeWordsOfProduct(r, w), x.negative != y.negative};
    }
    int m = arenaCurrentMark(a);
    int lw = x.wordCount + y.wordCount;
    uint64_t *w = arenaTakeZeroedWords(a, lw);
    for (int i = 0; i < x.wordCount; i++) {
        uint64_t c = 0;
        for (int j = 0; j < y.wordCount; j++) {
            uint64_t lo, c1, c2;
            uint64_t hi = mul64(x.words[i], y.words[j], &lo);
            lo = add64(lo, w[i + j], 0, &c1);
            lo = add64(lo, c, 0, &c2);
            w[i + j] = lo;
            c = hi + c1 + c2;
        }
        w[i + y.wordCount] = c;
    }
    MultiWordFloat z =
        normalizeIntoWords(r, n, w, lw, x.binaryExponent + y.binaryExponent, x.negative != y.negative);
    arenaReleaseToMark(a, m);
    return z;
}

// multiplyFloatByWord is Go's mpMulWord.
static MultiWordFloat multiplyFloatByWord(WordArena *a, int n, MultiWordFloat x, uint64_t w) {
    if (x.wordCount == 0 || w == 0) {
        return MULTI_WORD_FLOAT_ZERO;
    }
    uint64_t *r = arenaTakeWords(a, n);
    int m = arenaCurrentMark(a);
    uint64_t *p = arenaTakeWords(a, x.wordCount + 1);
    uint64_t c = 0;
    for (int i = 0; i < x.wordCount; i++) {
        uint64_t lo, c1;
        uint64_t hi = mul64(x.words[i], w, &lo);
        p[i] = add64(lo, c, 0, &c1);
        c = hi + c1;
    }
    p[x.wordCount] = c;
    MultiWordFloat z = normalizeIntoWords(r, n, p, x.wordCount + 1, x.binaryExponent, x.negative);
    arenaReleaseToMark(a, m);
    return z;
}

// divideBySmallWord (Go's divSmall) returns the quotient and remainder of hi*2^64 + lo by d, for
// hi < d < 2^32.
static inline uint64_t divideBySmallWord(uint64_t hi, uint64_t lo, uint64_t d, uint64_t *rem) {
    uint64_t t = hi << 32 | lo >> 32;
    uint64_t qh = t / d, r = t % d;
    t = r << 32 | (lo & 0xffffffffu);
    *rem = t % d;
    return qh << 32 | t / d;
}

// divideFloatByWord is Go's mpDivWord.
static MultiWordFloat divideFloatByWord(WordArena *a, int n, MultiWordFloat x, uint64_t w) {
    if (x.wordCount == 0) {
        return MULTI_WORD_FLOAT_ZERO;
    }
    uint64_t *r = arenaTakeWords(a, n);
    int m = arenaCurrentMark(a);
    int k = maxInt(n - x.wordCount, 0) + 1;
    int lq = x.wordCount + k;
    uint64_t *q = arenaTakeWords(a, lq);
    uint64_t rem = 0;
    if (w >> 32 == 0) {
        for (int i = x.wordCount - 1; i >= 0; i--) {
            q[i + k] = divideBySmallWord(rem, x.words[i], w, &rem);
        }
        for (int i = k - 1; i >= 0; i--) {
            q[i] = divideBySmallWord(rem, 0, w, &rem);
        }
    } else {
        for (int i = x.wordCount - 1; i >= 0; i--) {
            q[i + k] = divide128By64(rem, x.words[i], w, &rem);
        }
        for (int i = k - 1; i >= 0; i--) {
            q[i] = divide128By64(rem, 0, w, &rem);
        }
    }
    MultiWordFloat z = normalizeIntoWords(r, n, q, lq, x.binaryExponent - 64 * k, x.negative);
    arenaReleaseToMark(a, m);
    return z;
}

// shiftWordsLeft (Go's shlWords) sets r, which is zero and long enough, to w (l words) * 2^s.
static void shiftWordsLeft(uint64_t *r, const uint64_t *w, int l, unsigned s) {
    int ws = (int)(s / 64);
    unsigned bs = s % 64;
    for (int i = 0; i < l; i++) {
        r[i + ws] |= w[i] << bs;
        if (bs != 0) {
            r[i + ws + 1] = w[i] >> (64 - bs);
        }
    }
}

// compareMagnitudes is Go's mpCmpAbs.
static int compareMagnitudes(MultiWordFloat x, MultiWordFloat y) {
    if (x.wordCount == 0 && y.wordCount == 0) {
        return 0;
    }
    if (x.wordCount == 0) {
        return -1;
    }
    if (y.wordCount == 0) {
        return 1;
    }
    if (binaryExponentAbove(x) != binaryExponentAbove(y)) {
        return (binaryExponentAbove(x) < binaryExponentAbove(y)) ? -1 : 1;
    }
    int i = x.wordCount - 1, j = y.wordCount - 1;
    for (; i >= 0 && j >= 0; i--, j--) {
        if (x.words[i] != y.words[j]) {
            return (x.words[i] < y.words[j]) ? -1 : 1;
        }
    }
    for (; i >= 0; i--) {
        if (x.words[i] != 0) {
            return 1;
        }
    }
    for (; j >= 0; j--) {
        if (y.words[j] != 0) {
            return -1;
        }
    }
    return 0;
}

// addFloats is Go's mpAdd.
static MultiWordFloat addFloats(WordArena *a, int n, MultiWordFloat x, MultiWordFloat y) {
    if (x.wordCount == 0) {
        return normalizeInArena(a, n, y.words, y.wordCount, y.binaryExponent, y.negative);
    }
    if (y.wordCount == 0) {
        return normalizeInArena(a, n, x.words, x.wordCount, x.binaryExponent, x.negative);
    }
    if (binaryExponentAbove(x) < binaryExponentAbove(y)) {
        MultiWordFloat t = x;
        x = y;
        y = t;
    }
    if (binaryExponentAbove(x) - binaryExponentAbove(y) > 64 * n + 64) {
        return normalizeInArena(a, n, x.words, x.wordCount, x.binaryExponent, x.negative);
    }
    bool sub = x.negative != y.negative;
    if (sub && compareMagnitudes(x, y) < 0) {
        MultiWordFloat t = x;
        x = y;
        y = t;
    }
    uint64_t *r = arenaTakeWords(a, n);
    int m = arenaCurrentMark(a);
    int e = minInt(x.binaryExponent, y.binaryExponent);
    unsigned sx = (unsigned)(x.binaryExponent - e), sy = (unsigned)(y.binaryExponent - e);
    int l = maxInt(x.wordCount + (int)(sx / 64), y.wordCount + (int)(sy / 64)) + 2;
    uint64_t *p = arenaTakeZeroedWords(a, l);
    shiftWordsLeft(p, x.words, x.wordCount, sx);
    int ws = (int)(sy / 64);
    unsigned bs = sy % 64;
    uint64_t c = 0, low = 0;
    uint64_t *t = p + ws;
    for (int i = 0; i < y.wordCount; i++) {
        uint64_t w = y.words[i];
        uint64_t v = w << bs | low;
        low = 0;
        if (bs != 0) {
            low = w >> (64 - bs);
        }
        t[i] = sub ? sub64(t[i], v, c, &c) : add64(t[i], v, c, &c);
    }
    for (int i = y.wordCount; (c | low) != 0; i++) {
        t[i] = sub ? sub64(t[i], low, c, &c) : add64(t[i], low, c, &c);
        low = 0;
    }
    MultiWordFloat z = normalizeIntoWords(r, n, p, l, e, x.negative);
    arenaReleaseToMark(a, m);
    return z;
}

// subtractFloats is Go's mpSub.
static MultiWordFloat subtractFloats(WordArena *a, int n, MultiWordFloat x, MultiWordFloat y) {
    return addFloats(a, n, x, negateFloat(y));
}

// wordReciprocal (Go's reciprocal) returns floor((2^128-1)/d) - 2^64 for d with its top bit set.
// In C: without Go's 128/64 divide, by Moller and Granlund's table seed and Newton steps.
static uint64_t wordReciprocal(uint64_t d) { return vReciprocal_64_64_mgNewton(d); }

// divideByReciprocal (Go's divRecip) returns the quotient and remainder of
// hi*2^64 + lo by d, whose top bit is set and whose reciprocal is inv, for hi <
// d.
static uint64_t divideByReciprocal(uint64_t hi, uint64_t lo, uint64_t d, uint64_t inv, uint64_t *rem) {
    uint64_t q0, c;
    uint64_t q = mul64(inv, hi, &q0);
    q0 = add64(q0, lo, 0, &c);
    q = add64(q, hi, c, &c);
    q++;
    uint64_t r = lo - q * d;
    if (r > q0) {
        q--;
        r += d;
    }
    if (r >= d) {
        q++;
        r -= d;
    }
    *rem = r;
    return q;
}

// divideWords (Go's divWords) sets q (lq words) to the quotient of the integer u (lu words) by v
// (nv words), whose top bit is set. The top word of u is zero, lq = lu - nv,
// and u is overwritten.
static void divideWords(uint64_t *q, int lq, uint64_t *u, const uint64_t *v, int nv) {
    uint64_t inv = wordReciprocal(v[nv - 1]);
    if (nv == 1) {
        uint64_t r = 0;
        for (int i = lq - 1; i >= 0; i--) {
            q[i] = divideByReciprocal(r, u[i], v[0], inv, &r);
        }
        return;
    }
    uint64_t vn1 = v[nv - 1], vn2 = v[nv - 2];
    for (int j = lq - 1; j >= 0; j--) {
        uint64_t qhat = ~(uint64_t)0;
        uint64_t ujn = u[j + nv];
        if (ujn < vn1) {
            uint64_t rhat;
            qhat = divideByReciprocal(ujn, u[j + nv - 1], vn1, inv, &rhat);
            for (;;) {
                uint64_t lo;
                uint64_t hi = mul64(qhat, vn2, &lo);
                if (hi < rhat || (hi == rhat && lo <= u[j + nv - 2])) {
                    break;
                }
                qhat--;
                rhat += vn1;
                if (rhat < vn1) {
                    break;
                }
            }
        }
        uint64_t borrow = 0, carry = 0;
        for (int i = 0; i < nv; i++) {
            uint64_t lo, c;
            uint64_t hi = mul64(qhat, v[i], &lo);
            lo = add64(lo, carry, 0, &c);
            carry = hi + c;
            u[j + i] = sub64(u[j + i], lo, borrow, &borrow);
        }
        u[j + nv] = sub64(u[j + nv], carry, borrow, &borrow);
        if (borrow != 0) {
            qhat--;
            uint64_t c = 0;
            for (int i = 0; i < nv; i++) {
                u[j + i] = add64(u[j + i], v[i], c, &c);
            }
            u[j + nv] += c;
        }
        q[j] = qhat;
    }
}

// divideFloats is Go's mpDiv.
static MultiWordFloat divideFloats(WordArena *a, int n, MultiWordFloat x, MultiWordFloat y) {
    if (x.wordCount == 0) {
        return MULTI_WORD_FLOAT_ZERO;
    }
    uint64_t *r = arenaTakeWords(a, n);
    int m = arenaCurrentMark(a);
    int k = maxInt(n + 1 + y.wordCount - x.wordCount, 0);
    int lu = k + x.wordCount + 1;
    uint64_t *u = arenaTakeZeroedWords(a, lu);
    memcpy(u + k, x.words, (size_t)x.wordCount * sizeof(uint64_t));
    int lq = lu - y.wordCount;
    uint64_t *q = arenaTakeWords(a, lq);
    divideWords(q, lq, u, y.words, y.wordCount);
    MultiWordFloat z = normalizeIntoWords(r, n, q, lq, x.binaryExponent - 64 * k - y.binaryExponent,
                                          x.negative != y.negative);
    arenaReleaseToMark(a, m);
    return z;
}

bool divideWordStrings(uint64_t *quotient, const uint64_t *dividend, int dividendCount,
                       const uint64_t *divisor, int divisorCount) {
    if (divisorCount == 1) {
        // One word: the reciprocal division (divideByReciprocal) on the divisor
        // shifted up to set its top bit, and the dividend shifted with it.
        unsigned shift = (unsigned)leadingZeros64(divisor[0]);
        uint64_t normalized = divisor[0] << shift;
        uint64_t inverse = wordReciprocal(normalized);
        uint64_t remainder = (shift == 0) ? 0 : dividend[dividendCount - 1] >> (64 - shift);
        for (int i = dividendCount - 1; i >= 0; i--) {
            uint64_t below = (i > 0) ? dividend[i - 1] : 0;
            uint64_t word = (shift == 0) ? dividend[i] : (dividend[i] << shift | below >> (64 - shift));
            quotient[i] = divideByReciprocal(remainder, word, normalized, inverse, &remainder);
        }
        quotient[dividendCount] = 0;
        return remainder != 0;
    }
    // Knuth's algorithm D (divideWords) on the operands shifted so that the
    // divisor's top bit is set, with a zero word on top of the dividend.
    uint64_t shiftedDivisor[WORD_STRING_MAX_WORDS];
    uint64_t shiftedDividend[WORD_STRING_MAX_WORDS + 2];
    unsigned shift = (unsigned)leadingZeros64(divisor[divisorCount - 1]);
    for (int i = divisorCount - 1; i >= 0; i--) {
        uint64_t below = (i > 0) ? divisor[i - 1] : 0;
        shiftedDivisor[i] = (shift == 0) ? divisor[i] : (divisor[i] << shift | below >> (64 - shift));
    }
    for (int i = dividendCount; i >= 0; i--) {
        uint64_t word = (i < dividendCount) ? dividend[i] : 0;
        uint64_t below = (i > 0) ? dividend[i - 1] : 0;
        shiftedDividend[i] = (shift == 0) ? word : (word << shift | below >> (64 - shift));
    }
    shiftedDividend[dividendCount + 1] = 0;
    int dividendWords = dividendCount + 2;
    divideWords(quotient, dividendWords - divisorCount, shiftedDividend, shiftedDivisor, divisorCount);
    for (int i = 0; i < divisorCount; i++) {
        if (shiftedDividend[i] != 0) {
            return true;
        }
    }
    return false;
}

// MARK: - 128-bit integers

// makeUnsigned128 is Go's u128.
static inline UnsignedInt128 makeUnsigned128(uint64_t hi, uint64_t lo) { return (UnsignedInt128){lo, hi}; }

// powerOfTen128 (Go's pow10U) returns 10^k, for k in [0, 38].
static UnsignedInt128 powerOfTen128(int k) {
    if (k < 20) {
        return makeUnsigned128(0, pow10_64(k));
    }
    uint64_t lo;
    uint64_t hi = mul64(pow10_64(19), pow10_64(k - 19), &lo);
    return makeUnsigned128(hi, lo);
}

// compareUnsigned128 is Go's cmpU.
static int compareUnsigned128(UnsignedInt128 a, UnsignedInt128 b) {
    if (a.hi != b.hi) {
        return (a.hi < b.hi) ? -1 : 1;
    }
    if (a.lo != b.lo) {
        return (a.lo < b.lo) ? -1 : 1;
    }
    return 0;
}

// isOneUnsigned128 is Go's isOneU.
static inline bool isOneUnsigned128(UnsignedInt128 a) { return a.hi == 0 && a.lo == 1; }
// isZeroUnsigned128 is Go's isZeroU.
static inline bool isZeroUnsigned128(UnsignedInt128 a) { return (a.hi | a.lo) == 0; }

// addUnsigned128 is Go's addU.
static UnsignedInt128 addUnsigned128(UnsignedInt128 a, UnsignedInt128 b) {
    uint64_t c;
    uint64_t lo = add64(a.lo, b.lo, 0, &c);
    uint64_t hi = add64(a.hi, b.hi, c, &c);
    return makeUnsigned128(hi, lo);
}

// subtractUnsigned128 is Go's subU.
static UnsignedInt128 subtractUnsigned128(UnsignedInt128 a, UnsignedInt128 b) {
    uint64_t c;
    uint64_t lo = sub64(a.lo, b.lo, 0, &c);
    uint64_t hi = sub64(a.hi, b.hi, c, &c);
    return makeUnsigned128(hi, lo);
}

// multiplyUnsigned128 (Go's mulU) returns a * b and whether it fits in 128 bits.
static UnsignedInt128 multiplyUnsigned128(UnsignedInt128 a, UnsignedInt128 b, bool *fits) {
    if (a.hi != 0 && b.hi != 0) {
        *fits = false;
        return makeUnsigned128(0, 0);
    }
    uint64_t lo, l1, l2, c1, c2;
    uint64_t hi = mul64(a.lo, b.lo, &lo);
    uint64_t h1 = mul64(a.hi, b.lo, &l1);
    uint64_t h2 = mul64(a.lo, b.hi, &l2);
    hi = add64(hi, l1, 0, &c1);
    hi = add64(hi, l2, 0, &c2);
    *fits = (h1 | h2 | c1 | c2) == 0;
    return makeUnsigned128(hi, lo);
}

// divideUnsigned128ByWord (Go's divWordU) returns the quotient and remainder of a by d.
static UnsignedInt128 divideUnsigned128ByWord(UnsignedInt128 a, uint64_t d, uint64_t *rem) {
    uint64_t hi = a.hi / d, r = a.hi % d;
    uint64_t lo = divide128By64(r, a.lo, d, &r);
    *rem = r;
    return makeUnsigned128(hi, lo);
}

// bitLengthUnsigned128 is Go's lenU.
static int bitLengthUnsigned128(UnsignedInt128 a) {
    if (a.hi != 0) {
        return 64 + bitLength64(a.hi);
    }
    return bitLength64(a.lo);
}

// decimalDigitCount128 (Go's digitsU) returns the number of decimal digits of a, and 0 for zero.
static int decimalDigitCount128(UnsignedInt128 a) {
    int d = bitLengthUnsigned128(a) * 1233 >> 12;
    if (d < 39 && compareUnsigned128(a, powerOfTen128(d)) >= 0) {
        d++;
    }
    return d;
}

// stripTrailingZeros128 (Go's stripU) returns a nonzero a without its trailing
// decimal zeros, and how many there were.
static UnsignedInt128 stripTrailingZeros128(UnsignedInt128 a, int *n) {
    *n = 0;
    while ((a.lo & 1) == 0) {
        uint64_t r;
        UnsignedInt128 q = divideUnsigned128ByWord(a, 10, &r);
        if (r != 0) {
            break;
        }
        a = q;
        (*n)++;
    }
    return a;
}

// powerUnsigned128 (Go's powU) returns a^n and whether it fits in 128 bits.
static UnsignedInt128 powerUnsigned128(UnsignedInt128 a, unsigned n, bool *ok) {
    unsigned l = (unsigned)bitLengthUnsigned128(a);
    if (l > 1 && (n >= 128 || (l - 1) * n >= 128)) {
        *ok = false;
        return makeUnsigned128(0, 0);
    }
    UnsignedInt128 r = makeUnsigned128(0, 1);
    for (int i = bitLength64(n) - 1; i >= 0; i--) {
        bool fits;
        r = multiplyUnsigned128(r, r, &fits);
        if (!fits) {
            *ok = false;
            return r;
        }
        if (((n >> i) & 1) != 0) {
            r = multiplyUnsigned128(r, a, &fits);
            if (!fits) {
                *ok = false;
                return r;
            }
        }
    }
    *ok = true;
    return r;
}

// MARK: - Decimals

// farExp is an exponent beyond every format's range in either direction.
#define FAR_EXPONENT (1 << 24)

// clampExponent is Go's clampExp.
static int clampExponent(int64_t e) { return (int)minInt64(maxInt64(e, -FAR_EXPONENT), FAR_EXPONENT); }

// multiplyExponent (Go's mulExp) returns e * n, limited to +-2*farExp.
static int64_t multiplyExponent(int e, int64_t n) {
    if (e == 0 || n == 0) {
        return 0;
    }
    if (n > FAR_EXPONENT || n < -FAR_EXPONENT) {
        if ((e < 0) != (n < 0)) {
            return -2 * (int64_t)FAR_EXPONENT;
        }
        return 2 * (int64_t)FAR_EXPONENT;
    }
    return (int64_t)e * n;
}

#define DECIMAL128_DIGITS 34 // decimal128's digits

// nanResult is Go's resNaN.
static UnroundedResult nanResult(void) { return (UnroundedResult){{UNPACKED_NAN, false, {0, 0}, 0}, false}; }
// infinityResult is Go's resInf.
static UnroundedResult infinityResult(bool neg) {
    return (UnroundedResult){{UNPACKED_INFINITY, neg, {0, 0}, 0}, false};
}
// zeroResult is Go's resZero.
static UnroundedResult zeroResult(bool neg, int64_t e) {
    return (UnroundedResult){{UNPACKED_FINITE, neg, {0, 0}, clampExponent(e)}, false};
}
// oneResult is Go's resOne.
static UnroundedResult oneResult(void) {
    return (UnroundedResult){{UNPACKED_FINITE, false, {1, 0}, 0}, false};
}

// exactResult (Go's exact) returns the result for the exact value (-1)^neg * c * 10^e, written
// with the exponent nearest to pref that the precision allows.
static UnroundedResult exactResult(bool neg, UnsignedInt128 c, int64_t e, int64_t pref) {
    if (isZeroUnsigned128(c)) {
        return zeroResult(neg, pref);
    }
    int64_t k = minInt64(e - pref, (int64_t)(DECIMAL128_DIGITS - decimalDigitCount128(c)));
    if (k > 0) {
        bool fits;
        c = multiplyUnsigned128(c, powerOfTen128((int)k), &fits);
        e -= k;
    }
    return (UnroundedResult){{UNPACKED_FINITE, neg, c, clampExponent(e)}, false};
}

// stripOperandTrailingZeros (Go's strip) returns x, finite and not zero, with no trailing zeros.
static UnsignedInt128 stripOperandTrailingZeros(UnpackedDecimal x, int *e) {
    int n;
    UnsignedInt128 c = stripTrailingZeros128(x.coefficient, &n);
    *e = x.exponent + n;
    return c;
}

// isExactlyOne is Go's isOne.
static inline bool isExactlyOne(UnsignedInt128 c, int e) { return isOneUnsigned128(c) && e == 0; }
// isBelowOne is Go's belowOne.
static inline bool isBelowOne(UnsignedInt128 c, int e) { return decimalDigitCount128(c) + e <= 0; }
// isZeroOperand is Go's decIsZero.
static inline bool isZeroOperand(UnpackedDecimal x) {
    return x.kind == UNPACKED_FINITE && isZeroUnsigned128(x.coefficient);
}

// exactPower (Go's powExact) returns (c * 10^e)^n as N * 10^exp when that is a decimal of at most
// 38 digits; c has no trailing zeros and n is not 0.
static bool exactPower(UnsignedInt128 c, int e, int64_t n, UnsignedInt128 *N, int64_t *exp) {
    *exp = multiplyExponent(e, n);
    if (isOneUnsigned128(c)) {
        *N = c;
        return true;
    }
    if (n > 127 || n < -127) {
        return false;
    }
    bool ok;
    if (n > 0) {
        *N = powerUnsigned128(c, (unsigned)n, &ok);
        return ok;
    }
    int64_t m = -n;
    if ((c.hi == 0 && (c.lo & (c.lo - 1)) == 0) || (c.lo == 0 && (c.hi & (c.hi - 1)) == 0)) {
        // 1/2^a = 5^a / 10^a
        int64_t a = (int64_t)(bitLengthUnsigned128(c) - 1) * m;
        if (a > 55) {
            return false;
        }
        *N = powerUnsigned128(makeUnsigned128(0, 5), (unsigned)a, &ok);
        *exp -= a;
        return ok;
    }
    // 1/5^b = 2^b / 10^b
    int64_t b = 0;
    for (;;) {
        uint64_t r;
        UnsignedInt128 q = divideUnsigned128ByWord(c, 5, &r);
        if (r != 0) {
            break;
        }
        c = q;
        b++;
    }
    if (!isOneUnsigned128(c) || b * m > 127) {
        return false;
    }
    b *= m;
    *N = (b >= 64) ? makeUnsigned128((uint64_t)1 << (b - 64), 0) : makeUnsigned128(0, (uint64_t)1 << b);
    *exp -= b;
    return true;
}

// onePlusOperand (Go's onePlus) returns 1 + x as c * 10^e with c below 10^38
// and no trailing zeros, if it can be written so. x is finite, not zero and
// above -1.
static bool onePlusOperand(UnpackedDecimal x, UnsignedInt128 *cOut, int *eOut) {
    int e;
    UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
    *cOut = c;
    *eOut = e;
    if (e >= 0) {
        if (x.negative || e > 37) {
            return false;
        }
        bool fits;
        UnsignedInt128 v = multiplyUnsigned128(c, powerOfTen128(e), &fits);
        if (!fits || compareUnsigned128(v, powerOfTen128(38)) >= 0) {
            return false;
        }
        v = addUnsigned128(v, makeUnsigned128(0, 1));
        int n;
        v = stripTrailingZeros128(v, &n);
        *cOut = v;
        *eOut = n;
        return compareUnsigned128(v, powerOfTen128(38)) < 0;
    }
    if (-e > 37) {
        return false;
    }
    UnsignedInt128 one = powerOfTen128(-e);
    c = x.negative ? subtractUnsigned128(one, c) : addUnsigned128(one, c);
    int n;
    c = stripTrailingZeros128(c, &n);
    *cOut = c;
    *eOut = e + n;
    return true;
}

// MARK: - Constants

#define LN2_BINARY_EXPONENT (-576)
#define LN10_BINARY_EXPONENT (-574)
#define LOG_CONSTANT_WORDS 9

static const uint64_t LN2_WORDS[LOG_CONSTANT_WORDS] = {
    UINT64_C(0x3e96ca16224ae8c5), UINT64_C(0x27573b291169b825), UINT64_C(0xed2eae35c1382144),
    UINT64_C(0x559552fb4afa1b10), UINT64_C(0xe7b876206debac98), UINT64_C(0x8a0d175b8baafa2b),
    UINT64_C(0x40f343267298b62d), UINT64_C(0xc9e3b39803f2f6af), UINT64_C(0xb17217f7d1cf79ab),
};

static const uint64_t LN10_WORDS[LOG_CONSTANT_WORDS] = {
    UINT64_C(0x782cf8a28a8c911e), UINT64_C(0xfb8f788402e516d6), UINT64_C(0x2c622418410be2da),
    UINT64_C(0xcc70cbc02c5f0d68), UINT64_C(0x962f02d7b1a8105c), UINT64_C(0x83c61e8201f02d72),
    UINT64_C(0xe28fecf9da5df90e), UINT64_C(0xea56d62b82d30a28), UINT64_C(0x935d8dddaaa8ac16),
};

#define MAX_POWER_OF_TEN_RECIPROCAL 38

// POWER_OF_TEN_RECIPROCALS[k-1] is the first 192 bits of 10^-k, least significant word
// first: the integer part of 2^(t+191) / 10^k, where 10^k has t bits.
static const uint64_t POWER_OF_TEN_RECIPROCALS[MAX_POWER_OF_TEN_RECIPROCAL][3] = {
#include "PowerOfTenReciprocals192.inc"
};
// divideFloatByPowerOfTen is divideFloatByWord(a, n, x, 10^k), k from 0 to 19, with reciprocal
// multiplies in place of the divides: the same quotient words.
static MultiWordFloat divideFloatByPowerOfTen(WordArena *a, int n, MultiWordFloat x, int k) {
    if (x.wordCount == 0) {
        return MULTI_WORD_FLOAT_ZERO;
    }
    uint64_t *r = arenaTakeWords(a, n);
    int m = arenaCurrentMark(a);
    int kw = maxInt(n - x.wordCount, 0) + 1;
    int lq = x.wordCount + kw;
    uint64_t *q = arenaTakeWords(a, lq);
    uint64_t rem = 0;
    for (int i = x.wordCount - 1; i >= 0; i--) {
        q[i + kw] = udiv128_pow10(rem, x.words[i], k, &rem);
    }
    for (int i = kw - 1; i >= 0; i--) {
        q[i] = udiv128_pow10(rem, 0, k, &rem);
    }
    MultiWordFloat z = normalizeIntoWords(r, n, q, lq, x.binaryExponent - 64 * kw, x.negative);
    arenaReleaseToMark(a, m);
    return z;
}

// The functions below never write the words of an operand, so the constant
// tables can be operands: the casts drop const only for the MultiWordFloat type.
static MultiWordFloat powerOfTenReciprocal(int k) {
    return (MultiWordFloat){(uint64_t *)POWER_OF_TEN_RECIPROCALS[k - 1], 3,
                            -(bitLengthUnsigned128(powerOfTen128(k)) + 191), false};
}

// MARK: - Powers of ten

// powerOfTenFloat is Go's mpPow10.
static MultiWordFloat powerOfTenFloat(WordArena *a, int n, int e) {
    unsigned u = (e < 0) ? (unsigned)(-e) : (unsigned)e;
    int m0 = arenaCurrentMark(a);
    if (u < 20) {
        if (e < 0) {
            return arenaReleaseKeeping(
                a, m0, divideFloatByPowerOfTen(a, n, floatFromWord(a, n, 1), (int)u));
        }
        return floatFromWord(a, n, pow10_64(u));
    }
    uint64_t *slot = arenaTakeWords(a, n + 1);
    uint64_t one = 1;
    MultiWordFloat r = normalizeIntoWords(slot, n + 1, &one, 1, 0, false);
    MultiWordFloat p = floatFromWord(a, n + 1, 10);
    for (int i = bitLength64(u) - 1; i >= 0; i--) {
        int m = arenaCurrentMark(a);
        MultiWordFloat t = multiplyFloats(a, n + 1, r, r);
        if (((u >> i) & 1) != 0) {
            t = multiplyFloats(a, n + 1, t, p);
        }
        r = copyIntoSlot(slot, t);
        arenaReleaseToMark(a, m);
    }
    if (e < 0) {
        return arenaReleaseKeeping(a, m0, divideFloats(a, n, floatFromWord(a, n + 1, 1), r));
    }
    return arenaReleaseKeeping(a, m0, normalizeInArena(a, n, r.words, r.wordCount, r.binaryExponent, false));
}

#define MAX_EXACT_POWER_OF_TEN 76

// exactPowerOfTenFloat is Go's mpPow10Exact.
static MultiWordFloat exactPowerOfTenFloat(WordArena *a, int k) {
    if (k <= 38) {
        UnsignedInt128 p = powerOfTen128(k);
        if (p.hi == 0) {
            return floatFromWord(a, 1, p.lo);
        }
        return floatFromUnsigned128(a, 2, p.hi, p.lo);
    }
    UnsignedInt128 x = powerOfTen128(38), y = powerOfTen128(k - 38);
    uint64_t w[4], c, hi, lo;
    w[1] = mul64(x.lo, y.lo, &w[0]);
    hi = mul64(x.hi, y.lo, &lo);
    w[1] = add64(w[1], lo, 0, &c);
    w[2] = hi + c;
    hi = mul64(x.lo, y.hi, &lo);
    w[1] = add64(w[1], lo, 0, &c);
    w[2] = add64(w[2], hi, c, &c);
    w[3] = c;
    hi = mul64(x.hi, y.hi, &lo);
    w[2] = add64(w[2], lo, 0, &c);
    w[3] += hi + c;
    int l = 4;
    while (w[l - 1] == 0) {
        l--;
    }
    return normalizeIntoWords(arenaTakeWords(a, l), l, w, l, 0, false);
}

// floatFromDecimal (Go's mpDec) returns (-1)^neg * c * 10^e to within four
// units in the last of n words.
static MultiWordFloat floatFromDecimal(WordArena *a, int n, bool neg, UnsignedInt128 c, int e) {
    if (e < 0 && -e <= MAX_POWER_OF_TEN_RECIPROCAL && n == 3) {
        uint64_t store[3];
        WordArena t = {store, 0, 3, false};
        MultiWordFloat v =
            multiplyFloats(a, n, floatFromUnsigned128(&t, n, c.hi, c.lo), powerOfTenReciprocal(-e));
        v.negative = neg;
        return v;
    }
    int m = arenaCurrentMark(a);
    MultiWordFloat v = floatFromUnsigned128(a, n, c.hi, c.lo);
    if (e > 0 && e < 20) {
        v = multiplyFloatByWord(a, n, v, pow10_64(e));
    } else if (e < 0 && -e < 20) {
        v = divideFloatByPowerOfTen(a, n, v, -e);
    } else if (e > 0 && e <= MAX_EXACT_POWER_OF_TEN) {
        v = multiplyFloats(a, n, v, exactPowerOfTenFloat(a, e));
    } else if (e < 0 && -e <= MAX_EXACT_POWER_OF_TEN) {
        v = divideFloats(a, n, v, exactPowerOfTenFloat(a, -e));
    } else if (e != 0) {
        v = multiplyFloats(a, n, v, powerOfTenFloat(a, n, e));
    }
    v.negative = neg;
    return arenaReleaseKeeping(a, m, v);
}

// scaleByPowerOfTen (Go's mpScale10) returns v * 10^-q to within four units in the last of n words.
static MultiWordFloat scaleByPowerOfTen(WordArena *a, int n, MultiWordFloat v, int q) {
    uint64_t store[4];
    WordArena t = {store, 0, 4, false};
    if (q == 0) {
        return normalizeInArena(a, n, v.words, v.wordCount, v.binaryExponent, v.negative);
    }
    if (q > 0 && q <= MAX_POWER_OF_TEN_RECIPROCAL && n == 3) {
        return multiplyFloats(a, n, v, powerOfTenReciprocal(q));
    }
    if (q < 0 && q >= -MAX_EXACT_POWER_OF_TEN) {
        return multiplyFloats(a, n, v, exactPowerOfTenFloat(&t, -q));
    }
    if (q > 0 && q <= MAX_EXACT_POWER_OF_TEN) {
        return divideFloats(a, n, v, exactPowerOfTenFloat(&t, q));
    }
    int m = arenaCurrentMark(a);
    return arenaReleaseKeeping(a, m, multiplyFloats(a, n, v, powerOfTenFloat(a, n, -q)));
}

// MARK: - Powers, logarithms, the exponential

// The outcomes of an evaluation other than a value (Go's ev* constants).
enum {
    EVALUATION_VALUE,
    EVALUATION_JUST_ABOVE,
    EVALUATION_JUST_BELOW,
    EVALUATION_OVERFLOW,
    EVALUATION_UNDERFLOW
};

#define MAX_POWER_BY_SQUARING (1 << 20)

// integerPower (Go's mpPowInt) returns b^k for a positive b and |k| <= 2^20, by repeated squaring.
static MultiWordFloat integerPower(WordArena *a, int n, MultiWordFloat b, int64_t k, int *ev) {
    uint64_t u = (k < 0) ? (uint64_t)(-k) : (uint64_t)k;
    bool huge = false, tiny = false;
    int64_t t = binaryExponentAbove(b);
    if (t > 1) {
        huge = u * (uint64_t)(t - 1) > ((uint64_t)1 << 24);
    } else if (t < 0) {
        tiny = u * (uint64_t)(-t) > ((uint64_t)1 << 24);
    }
    if ((huge && k > 0) || (tiny && k < 0)) {
        *ev = EVALUATION_OVERFLOW;
        return MULTI_WORD_FLOAT_ZERO;
    }
    if (huge || tiny) {
        *ev = EVALUATION_UNDERFLOW;
        return MULTI_WORD_FLOAT_ZERO;
    }
    *ev = EVALUATION_VALUE;
    int m0 = arenaCurrentMark(a);
    uint64_t *slot = arenaTakeWords(a, n);
    if (u == 0) {
        uint64_t one = 1;
        return normalizeIntoWords(slot, n, &one, 1, 0, false);
    }
    MultiWordFloat r;
    if (n == 3 && b.wordCount == 3) {
        uint64_t w[3];
        int exp = powerOfThreeWords(w, b.words, b.binaryExponent, u);
        memcpy(slot, w, sizeof w);
        r = (MultiWordFloat){slot, 3, exp, false};
    } else {
        r = normalizeIntoWords(slot, n, b.words, b.wordCount, b.binaryExponent, b.negative);
        for (int i = bitLength64(u) - 2; i >= 0 && !a->overflowed; i--) {
            int m = arenaCurrentMark(a);
            MultiWordFloat tt = multiplyFloats(a, n, r, r);
            if (((u >> i) & 1) != 0) {
                tt = multiplyFloats(a, n, tt, b);
            }
            r = copyIntoSlot(slot, tt);
            arenaReleaseToMark(a, m);
        }
    }
    if (k < 0) {
        r = divideFloats(a, n, floatFromWord(a, n, 1), r);
    }
    return arenaReleaseKeeping(a, m0, r);
}

// seriesTermWords is Go's termWords.
static int seriesTermWords(int n, int top) {
    return minInt(maxInt((64 * n + top + 8 + bitLength64((uint64_t)n) + 63) / 64, 1), n);
}

// truncateToTopWords (Go's mpTop) returns x truncated to its first k words, if it has more .
static MultiWordFloat truncateToTopWords(MultiWordFloat x, int k) {
    int d = x.wordCount - k;
    if (d > 0) {
        x.words += d;
        x.wordCount = k;
        x.binaryExponent += 64 * d;
    }
    return x;
}

// multiplyFloatByInteger is Go's mpMulInt.
static MultiWordFloat multiplyFloatByInteger(WordArena *a, int n, MultiWordFloat x, int64_t k) {
    if (k < 0) {
        return negateFloat(multiplyFloatByWord(a, n, x, (uint64_t)(-k)));
    }
    return multiplyFloatByWord(a, n, x, (uint64_t)k);
}

// twiceAtanh (Go's mpAtanh2) returns 2 atanh(z) = ln((1+z)/(1-z)), for |z| <= 1/2.
static MultiWordFloat twiceAtanh(WordArena *a, int n, MultiWordFloat z) {
    if (z.wordCount == 0) {
        return MULTI_WORD_FLOAT_ZERO;
    }
    int m0 = arenaCurrentMark(a);
    MultiWordFloat w = multiplyFloats(a, n, z, z);
    uint64_t *sumSlot = arenaTakeWords(a, n), *pSlot = arenaTakeWords(a, n);
    uint64_t one = 1;
    MultiWordFloat sum = normalizeIntoWords(sumSlot, n, &one, 1, 0, false);
    MultiWordFloat p = copyIntoSlot(pSlot, sum);
    for (uint64_t k = 3; !a->overflowed; k += 2) {
        int m = arenaCurrentMark(a);
        int nk = seriesTermWords(n, binaryExponentAbove(p) + binaryExponentAbove(w));
        p = copyIntoSlot(pSlot, multiplyFloats(a, nk, truncateToTopWords(p, nk), truncateToTopWords(w, nk)));
        if (p.wordCount == 0 || binaryExponentAbove(p) < -(64 * n + 2)) {
            break;
        }
        sum = copyIntoSlot(sumSlot, addFloats(a, n, sum, divideFloatByWord(a, nk, p, k)));
        arenaReleaseToMark(a, m);
    }
    return arenaReleaseKeeping(a, m0, scaleByPowerOfTwo(multiplyFloats(a, n, z, sum), 1));
}

// ln2BySeries is Go's mpLn2Series.
static MultiWordFloat ln2BySeries(WordArena *a, int n) {
    int m = arenaCurrentMark(a);
    return arenaReleaseKeeping(a, m, twiceAtanh(a, n, divideFloatByWord(a, n, floatFromWord(a, n, 1), 3)));
}

// ln2Float is Go's mpLn2.
static MultiWordFloat ln2Float(WordArena *a, int n) {
    if (n <= LOG_CONSTANT_WORDS) {
        return (MultiWordFloat){(uint64_t *)LN2_WORDS + (LOG_CONSTANT_WORDS - n), n,
                                LN2_BINARY_EXPONENT + 64 * (LOG_CONSTANT_WORDS - n), false};
    }
    return ln2BySeries(a, n);
}

// ln10Float is Go's mpLn10.
static MultiWordFloat ln10Float(WordArena *a, int n) {
    if (n <= LOG_CONSTANT_WORDS) {
        return (MultiWordFloat){(uint64_t *)LN10_WORDS + (LOG_CONSTANT_WORDS - n), n,
                                LN10_BINARY_EXPONENT + 64 * (LOG_CONSTANT_WORDS - n), false};
    }
    int m = arenaCurrentMark(a);
    return arenaReleaseKeeping(
        a, m,
        addFloats(a, n, multiplyFloatByWord(a, n, ln2BySeries(a, n), 3),
                  twiceAtanh(a, n, divideFloatByWord(a, n, floatFromWord(a, n, 1), 9))));
}

// multiplyWordsTo128 is Go's mulWordU.
static UnsignedInt128 multiplyWordsTo128(uint64_t a, uint64_t b) {
    uint64_t lo;
    uint64_t hi = mul64(a, b, &lo);
    return makeUnsigned128(hi, lo);
}

// naturalLog (Go's mpLn) returns ln(c * 10^e), for 0 < c < 10^38. The value must not be 1.
static MultiWordFloat naturalLog(WordArena *a, int n, UnsignedInt128 c, int e) {
    int d = decimalDigitCount128(c) - 1;
    UnsignedInt128 p = powerOfTen128(d);
    if (compareUnsigned128(c, addUnsigned128(p, addUnsigned128(p, p))) >= 0) {
        d++;
    }
    p = powerOfTen128(d);
    int b = bitLengthUnsigned128(c) - bitLengthUnsigned128(p);
    int m0 = arenaCurrentMark(a);
    uint64_t tc = floatFromUnsigned128(a, 1, c.hi, c.lo).words[0];
    uint64_t tp = floatFromUnsigned128(a, 1, p.hi, p.lo).words[0];
    if (compareUnsigned128(multiplyWordsTo128(tc, 70), multiplyWordsTo128(tp, 99)) >= 0) {
        b++;
    } else if (compareUnsigned128(multiplyWordsTo128(tc, 99), multiplyWordsTo128(tp, 70)) < 0) {
        b--;
    }
    MultiWordFloat num = floatFromUnsigned128(a, n, c.hi, c.lo), den = floatFromUnsigned128(a, n, p.hi, p.lo);
    if (b < 0) {
        num = scaleByPowerOfTwo(num, -b);
    } else {
        den = scaleByPowerOfTwo(den, b);
    }
    MultiWordFloat z = divideFloats(a, n, subtractFloats(a, n, num, den), addFloats(a, n, num, den));
    MultiWordFloat v = twiceAtanh(a, n, z);
    if (b != 0) {
        v = addFloats(a, n, v, multiplyFloatByInteger(a, n, ln2Float(a, n), (int64_t)b));
    }
    if (e + d != 0) {
        v = addFloats(a, n, v, multiplyFloatByInteger(a, n, ln10Float(a, n), (int64_t)(e + d)));
    }
    return arenaReleaseKeeping(a, m0, v);
}

// naturalLogOnePlus (Go's mpLn1p) returns ln(1+x) for a finite x above -1 and not zero.
static MultiWordFloat naturalLogOnePlus(WordArena *a, int n, UnpackedDecimal x) {
    UnsignedInt128 c;
    int e;
    if (onePlusOperand(x, &c, &e)) {
        return naturalLog(a, n, c, e);
    }
    int m = arenaCurrentMark(a);
    c = stripOperandTrailingZeros(x, &e);
    MultiWordFloat xf = floatFromDecimal(a, n, x.negative, c, e);
    MultiWordFloat two = floatFromWord(a, n, 2);
    if (e < 0) {
        return arenaReleaseKeeping(a, m, twiceAtanh(a, n, divideFloats(a, n, xf, addFloats(a, n, two, xf))));
    }
    MultiWordFloat inv = divideFloats(a, n, floatFromWord(a, n, 1), xf);
    return arenaReleaseKeeping(
        a, m,
        addFloats(a, n, naturalLog(a, n, c, e),
                  twiceAtanh(a, n, divideFloats(a, n, inv, addFloats(a, n, two, inv)))));
}

// integerPartAndNearness (Go's mpFloor) returns the integer part of |x| as a
// 128-bit integer; near reports that the fraction is within 2^guard units of
// x's last bit of 0 or of 1. ok is false if the integer part does not fit or x
// has too few fraction bits.
static uint64_t wordAtBit(MultiWordFloat x, int p) {
    int i = p >> 6;
    unsigned s = (unsigned)(p & 63);
    uint64_t w = 0;
    if (i < x.wordCount) {
        w = x.words[i] >> s;
    }
    if (s != 0 && i + 1 < x.wordCount) {
        w |= x.words[i + 1] << (64 - s);
    }
    return w;
}

// integerPartAndNearness is Go's mpFloor.
static bool integerPartAndNearness(MultiWordFloat x, int guard, uint64_t *hi, uint64_t *lo, bool *near) {
    int fracBits = -x.binaryExponent;
    if (x.wordCount == 0 || fracBits < guard + 2 || binaryExponentAbove(x) > 128) {
        *hi = *lo = 0;
        *near = false;
        return false;
    }
    bool zeros = true, ones = true;
    for (int p = guard; p < fracBits; p += 64) {
        uint64_t w = wordAtBit(x, p);
        int k = fracBits - p;
        if (k < 64) {
            w |= ~(uint64_t)0 << k;
            if (w != ~(uint64_t)0) {
                ones = false;
            }
            w &= ~(~(uint64_t)0 << k);
            if (w != 0) {
                zeros = false;
            }
            break;
        }
        if (w != 0) {
            zeros = false;
        }
        if (w != ~(uint64_t)0) {
            ones = false;
        }
    }
    *hi = wordAtBit(x, fracBits + 64);
    *lo = wordAtBit(x, fracBits);
    *near = zeros || ones;
    return true;
}

// exponentialOfSmall is Go's mpExpSmall.
static MultiWordFloat exponentialOfSmall(WordArena *a, int n, MultiWordFloat r) {
    const int j = 12;
    int m0 = arenaCurrentMark(a);
    uint64_t *sumSlot = arenaTakeWords(a, n), *termSlot = arenaTakeWords(a, n);
    uint64_t one = 1;
    MultiWordFloat sum = normalizeIntoWords(sumSlot, n, &one, 1, 0, false);
    if (r.wordCount != 0) {
        r = scaleByPowerOfTwo(r, -j);
        int m = arenaCurrentMark(a);
        sum = copyIntoSlot(sumSlot, addFloats(a, n, sum, r));
        arenaReleaseToMark(a, m);
        MultiWordFloat term = r;
        for (uint64_t i = 2; !a->overflowed; i++) {
            m = arenaCurrentMark(a);
            int ni = seriesTermWords(n, binaryExponentAbove(term) + binaryExponentAbove(r));
            term =
                copyIntoSlot(termSlot, divideFloatByWord(a, ni,
                                                         multiplyFloats(a, ni, truncateToTopWords(term, ni),
                                                                        truncateToTopWords(r, ni)),
                                                         i));
            if (term.wordCount == 0 || binaryExponentAbove(term) < -(64 * n + 2)) {
                break;
            }
            sum = copyIntoSlot(sumSlot, addFloats(a, n, sum, term));
            arenaReleaseToMark(a, m);
        }
    }
    for (int i = 0; i < j; i++) {
        int m = arenaCurrentMark(a);
        sum = copyIntoSlot(sumSlot, multiplyFloats(a, n, sum, sum));
        arenaReleaseToMark(a, m);
    }
    return arenaReleaseKeeping(a, m0, sum);
}

// exponential (Go's mpExp) returns e^t, t not zero.
static MultiWordFloat exponential(WordArena *a, int n, MultiWordFloat t, int *ev) {
    *ev = EVALUATION_VALUE;
    if (binaryExponentAbove(t) > 15) {
        *ev = t.negative ? EVALUATION_UNDERFLOW : EVALUATION_OVERFLOW;
        return MULTI_WORD_FLOAT_ZERO;
    }
    if (binaryExponentAbove(t) < -(64 * n - 50)) {
        *ev = t.negative ? EVALUATION_JUST_BELOW : EVALUATION_JUST_ABOVE;
        return MULTI_WORD_FLOAT_ZERO;
    }
    if (binaryExponentAbove(t) < -1) {
        return exponentialOfSmall(a, n, t);
    }
    int m = arenaCurrentMark(a);
    MultiWordFloat ln2 = ln2Float(a, n + 1);
    uint64_t halfWord = (uint64_t)1 << 63;
    MultiWordFloat half = {&halfWord, 1, -64, t.negative};
    uint64_t hi, lo;
    bool near;
    integerPartAndNearness(addFloats(a, 2, divideFloats(a, 2, t, ln2), half), 0, &hi, &lo, &near);
    int64_t k = (int64_t)lo;
    if (t.negative) {
        k = -k;
    }
    MultiWordFloat r = subtractFloats(a, n + 1, t, multiplyFloatByInteger(a, n + 1, ln2, k));
    return arenaReleaseKeeping(
        a, m,
        scaleByPowerOfTwo(
            exponentialOfSmall(a, n,
                               normalizeInArena(a, n, r.words, r.wordCount, r.binaryExponent, r.negative)),
            (int)k));
}

// MARK: - The digits

#define GUARD_BITS 44
#define LOG10_TWO INT64_C(330985980541) // log10(2) * 2^40, truncated

// leadingDecimalDigits (Go's mpDigits) returns the first k digits of v, which is positive: c with
// 10^(k-1) <= c < 10^k and c <= v/10^q < c+1. It returns false if an error of
// up to 2^GUARD_BITS units in the last place of v could change c.
static bool leadingDecimalDigits(WordArena *a, int n, MultiWordFloat v, int k, UnsignedInt128 *c, int *qOut) {
    int q = (int)(((int64_t)(binaryExponentAbove(v) - 1) * LOG10_TWO) >> 40) - (k - 1);
    for (int try = 0; try < 4; try++) {
        int m = arenaCurrentMark(a);
        uint64_t hi, lo;
        bool near;
        bool fits = integerPartAndNearness(scaleByPowerOfTen(a, n, v, q), GUARD_BITS, &hi, &lo, &near);
        arenaReleaseToMark(a, m);
        *c = makeUnsigned128(hi, lo);
        *qOut = q;
        if (!fits || compareUnsigned128(*c, powerOfTen128(k)) >= 0) {
            q++;
        } else if (compareUnsigned128(*c, powerOfTen128(k - 1)) < 0) {
            q--;
        } else {
            return !near;
        }
    }
    *qOut = q;
    return false;
}

// MARK: - Evaluation

typedef enum {
    EVALUATE_POWER_BY_SQUARING,
    EVALUATE_COMPOUND_OF_HUGE,
    EVALUATE_POWER_BY_LOG,
    EVALUATE_COMPOUND_BY_LOG,
    EVALUATE_EXP,                // Go's evalExp: e^(+-c * 10^e)
    EVALUATE_LOG,                // Go's evalLog: |ln(c * 10^e)|
    EVALUATE_LOG10,              // Go's evalLog10: |log10(c * 10^e)|
    EVALUATE_ROOTN,              // Go's evalRootn: the nth root of c * 10^e
    EVALUATE_POW,                // Go's evalPow: (c * 10^e)^(+-c2 * 10^e2)
    EVALUATE_EXP10,              // not in Go: 10^(+-c * 10^e), as e^(x ln 10)
    EVALUATE_LOG_ONE_PLUS,       // not in Go: |ln(1 + x)|, |log2(1 + x)| or |log10(1 + x)|
    EVALUATE_EXP_MINUS_ONE,      // not in Go: |e^x - 1|, |2^x - 1| or |10^x - 1|
    EVALUATE_EXP2,               // Go's evalExp with base 2: 2^(+-c * 10^e), as e^(x ln 2)
    EVALUATE_LOG2                // Go's evalLog2: |log2(c * 10^e)|
} EvaluationKind;

// A value for evaluateWithRisingPrecision to compute (Go's eval).
typedef struct {
    EvaluationKind kind;
    UnsignedInt128 baseCoefficient;  // the base of a power, the operand of exp, log or rootn:
    int baseExponent;                // baseCoefficient * 10^baseExponent, without trailing zeros
    int64_t power;                   // the count of a power or a root
    UnpackedDecimal compoundOperand; // the operand of a compound or of ln(1 + x)
    int farBit;    // EVALUATE_COMPOUND_OF_HUGE (Go's evalCompoundFar): 2|n|/x is below 2^farBit
    bool farExact; // EVALUATE_COMPOUND_OF_HUGE: x^n is a short decimal
    bool negative; // the sign of exp's argument or of pow's y
    UnsignedInt128 exponentCoefficient; // pow's |y| = exponentCoefficient * 10^exponentExponent
    int exponentExponent;
    int logBase;   // EVALUATE_LOG_ONE_PLUS and EVALUATE_EXP_MINUS_ONE: 0 (e), 2 or 10
    int operandBitsAbove; // EVALUATE_LOG_ONE_PLUS, EVALUATE_EXP_MINUS_ONE: |x| < 2^operandBitsAbove
    int64_t tenPower;     // EVALUATE_LOG_ONE_PLUS, base 10: k > 0 when x = 10^k, else 0
} Evaluation;

// approximateFloat returns x as a double, from its top word: within a part in 2^52.
static double approximateFloat(MultiWordFloat x) {
    if (x.wordCount == 0) {
        return 0;
    }
    double v = ldexp((double)x.words[x.wordCount - 1], x.binaryExponent + 64 * (x.wordCount - 1));
    return x.negative ? -v : v;
}

// expMinusOneValue returns |b^x - 1| (b is e, 2 or 10, by logBase) for the decimal x = (-1)^neg *
// c * 10^e, to within a relative 2^-(64n-30), or reports the outcomes that are not a value. The
// subtraction loses as many bits as |b^x - 1| is below b^x, and |x| is at least 2^-(64n-50) here, so
// the exponential runs at up to n + 1 more words.
static MultiWordFloat expMinusOneValue(WordArena *a, int n, const Evaluation *v, int *ev) {
    MultiWordFloat t = floatFromDecimal(a, n, v->negative, v->baseCoefficient, v->baseExponent);
    if (v->logBase == 10) {
        t = multiplyFloats(a, n, t, ln10Float(a, n));
    } else if (v->logBase == 2) {
        t = multiplyFloats(a, n, t, ln2Float(a, n));
    }
    int top = binaryExponentAbove(t);
    if (top > 15) {
        if (t.negative) { // b^x < 2^-40000: 1 less a little
            *ev = EVALUATION_JUST_BELOW;
            return MULTI_WORD_FLOAT_ZERO;
        }
        *ev = EVALUATION_OVERFLOW;
        return MULTI_WORD_FLOAT_ZERO;
    }
    if (t.negative && -approximateFloat(t) > 0.6932 * (64 * n - 50) + 1) {
        // b^x = e^t is below 2^-(64n-50): |b^x - 1| is 1 less a little.
        *ev = EVALUATION_JUST_BELOW;
        return MULTI_WORD_FLOAT_ZERO;
    }
    if (top < -(64 * n - 31)) {
        // e^t - 1 = t (1 + t/2 + ...): t is within a relative 2^-(64n-31) of it (only 2^x - 1 and
        // 10^x - 1 come here; a tiny e^x - 1 is reported as x and a bit).
        t.negative = false;
        return t;
    }
    int m = n + ((top < 0) ? (-top + 2 + 63) / 64 : 0);
    if (m != n) {
        t = floatFromDecimal(a, m, v->negative, v->baseCoefficient, v->baseExponent);
        if (v->logBase == 10) {
            t = multiplyFloats(a, m, t, ln10Float(a, m));
        } else if (v->logBase == 2) {
            t = multiplyFloats(a, m, t, ln2Float(a, m));
        }
    }
    MultiWordFloat bx = exponential(a, m, t, ev);
    if (*ev == EVALUATION_UNDERFLOW) {
        *ev = EVALUATION_JUST_BELOW;
    }
    if (*ev != EVALUATION_VALUE) {
        return MULTI_WORD_FLOAT_ZERO;
    }
    MultiWordFloat r = subtractFloats(a, m, bx, floatFromWord(a, m, 1));
    return normalizeInArena(a, n, r.words, r.wordCount, r.binaryExponent, false);
}

// runEvaluation is Go's evalRun.
static MultiWordFloat runEvaluation(const Evaluation *v, WordArena *a, int n, int *ev) {
    MultiWordFloat t;
    switch (v->kind) {
    case EVALUATE_POWER_BY_SQUARING:
        return integerPower(a, n, floatFromDecimal(a, n, false, v->baseCoefficient, v->baseExponent),
                            v->power, ev);
    case EVALUATE_COMPOUND_OF_HUGE:
        if (v->farBit >= -(64 * n - 50)) {
            t = multiplyFloatByInteger(a, n, naturalLogOnePlus(a, n, v->compoundOperand), v->power);
        } else if (!v->farExact) {
            t = multiplyFloatByInteger(a, n, naturalLog(a, n, v->baseCoefficient, v->baseExponent), v->power);
        } else {
            *ev = (v->power < 0) ? EVALUATION_JUST_BELOW : EVALUATION_JUST_ABOVE;
            return MULTI_WORD_FLOAT_ZERO;
        }
        break;
    case EVALUATE_POWER_BY_LOG:
        t = multiplyFloatByInteger(a, n, naturalLog(a, n, v->baseCoefficient, v->baseExponent), v->power);
        break;
    case EVALUATE_COMPOUND_BY_LOG:
        t = multiplyFloatByInteger(a, n, naturalLogOnePlus(a, n, v->compoundOperand), v->power);
        break;
    case EVALUATE_EXP:
        t = floatFromDecimal(a, n, v->negative, v->baseCoefficient, v->baseExponent);
        break;
    case EVALUATE_EXP10:
        t = multiplyFloats(a, n, floatFromDecimal(a, n, v->negative, v->baseCoefficient, v->baseExponent),
                           ln10Float(a, n));
        break;
    case EVALUATE_EXP2:
        t = multiplyFloats(a, n, floatFromDecimal(a, n, v->negative, v->baseCoefficient, v->baseExponent),
                           ln2Float(a, n));
        break;
    case EVALUATE_LOG:
    case EVALUATE_LOG2:
    case EVALUATE_LOG10: {
        MultiWordFloat r = naturalLog(a, n, v->baseCoefficient, v->baseExponent);
        if (v->kind == EVALUATE_LOG10) {
            r = divideFloats(a, n, r, ln10Float(a, n));
        } else if (v->kind == EVALUATE_LOG2) {
            r = divideFloats(a, n, r, ln2Float(a, n));
        }
        r.negative = false;
        return r;
    }
    case EVALUATE_ROOTN: {
        uint64_t u = (v->power < 0) ? (uint64_t)0 - (uint64_t)v->power : (uint64_t)v->power;
        t = divideFloatByWord(a, n, naturalLog(a, n, v->baseCoefficient, v->baseExponent), u);
        t.negative = t.negative != (v->power < 0);
        break;
    }
    case EVALUATE_POW:
        t = multiplyFloats(a, n, floatFromDecimal(a, n, v->negative, v->exponentCoefficient, v->exponentExponent),
                           naturalLog(a, n, v->baseCoefficient, v->baseExponent));
        break;
    case EVALUATE_LOG_ONE_PLUS: {
        if (v->logBase == 0 && v->operandBitsAbove < -(64 * n - 50)) {
            // ln(1 + x) = x - x^2/2 + ...: |x| and a little less for x > 0, a little more for x < 0.
            *ev = v->compoundOperand.negative ? EVALUATION_JUST_ABOVE : EVALUATION_JUST_BELOW;
            return MULTI_WORD_FLOAT_ZERO;
        }
        if (v->tenPower * 3321 / 1000 > 64 * n - 50) {
            // log10(1 + 10^k) = k + log10(1 + 10^-k): k and a little more, the little being below
            // what n words show.
            *ev = EVALUATION_JUST_ABOVE;
            return MULTI_WORD_FLOAT_ZERO;
        }
        MultiWordFloat r = naturalLogOnePlus(a, n, v->compoundOperand);
        if (v->logBase == 2) {
            r = divideFloats(a, n, r, ln2Float(a, n));
        } else if (v->logBase == 10) {
            r = divideFloats(a, n, r, ln10Float(a, n));
        }
        r.negative = false;
        return r;
    }
    default: // EVALUATE_EXP_MINUS_ONE
        if (v->logBase == 0 && v->operandBitsAbove < -(64 * n - 50)) {
            // e^x - 1 = x + x^2/2 + ...: |x| and a little more for x > 0, a little less for x < 0.
            *ev = v->negative ? EVALUATION_JUST_BELOW : EVALUATION_JUST_ABOVE;
            return MULTI_WORD_FLOAT_ZERO;
        }
        return expMinusOneValue(a, n, v, ev);
    }
    return exponential(a, n, t, ev);
}

#define FAR_BINARY_EXPONENT (1 << 17)

// The store of an evaluation. Go's first evaluation, at 3 words, uses up to 53
// words of it and a second, at 6, up to 101; each doubling about doubles that.
// An evaluation runs at n words only if STORE_WORDS_PER_PRECISION_WORD * n + STORE_SLACK_WORDS fit,
// which allows 3, 6, ..., 96 words: beyond Go's first two attempts (one value
// in 2^24 needs a second) by four doublings.
#define EVALUATION_STORE_WORDS 4096
#define STORE_WORDS_PER_PRECISION_WORD 24
#define STORE_SLACK_WORDS 128

// evaluateWithRisingPrecision (Go's ziv) returns the result for the positive,
// inexact value that v computes, with the sign neg (with scale 0): the first 37
// digits of the value and sticky, once an evaluation is close enough to be sure
// of them.
static UnroundedResult evaluateWithRisingPrecision(bool neg, UnpackedDecimal near, const Evaluation *v) {
    const int k = DECIMAL128_DIGITS + 3;
    if (isZeroUnsigned128(near.coefficient)) {
        near.coefficient.lo = 1;
    }
    uint64_t store[EVALUATION_STORE_WORDS];
    WordArena a = {store, 0, EVALUATION_STORE_WORDS, false};
    UnroundedResult last = {{UNPACKED_FINITE, neg, {1, 0}, 0}, true};
    for (int n = 3;; n *= 2) {
        if (STORE_WORDS_PER_PRECISION_WORD * n + STORE_SLACK_WORDS > EVALUATION_STORE_WORDS) {
            // Go doubles on to 4096 words. A value that 96 words (6144 bits)
            // cannot separate from a number of 37 digits is one in about
            // 2^6000; the last digits found are used.
            return last;
        }
        arenaReleaseToMark(&a, 0);
        a.overflowed = false;
        int ev = EVALUATION_VALUE;
        MultiWordFloat x = runEvaluation(v, &a, n, &ev);
        if (a.overflowed) {
            continue; // the value is not used: try a precision that fits
        }
        if (ev == EVALUATION_VALUE) {
            int t = binaryExponentAbove(x);
            if (t > FAR_BINARY_EXPONENT) {
                ev = EVALUATION_OVERFLOW;
            } else if (t < -FAR_BINARY_EXPONENT) {
                ev = EVALUATION_UNDERFLOW;
            }
        }
        UnroundedResult r = {{UNPACKED_FINITE, neg, {0, 0}, 0}, true};
        switch (ev) {
        case EVALUATION_JUST_ABOVE:
        case EVALUATION_JUST_BELOW: {
            r.value.coefficient = near.coefficient;
            r.value.exponent = near.exponent;
            int j = k - decimalDigitCount128(r.value.coefficient);
            if (j > 0) {
                bool fits;
                r.value.coefficient = multiplyUnsigned128(r.value.coefficient, powerOfTen128(j), &fits);
                r.value.exponent -= j;
            }
            if (ev == EVALUATION_JUST_BELOW) {
                r.value.coefficient = subtractUnsigned128(r.value.coefficient, makeUnsigned128(0, 1));
            }
            break;
        }
        case EVALUATION_OVERFLOW:
            r.value.coefficient = makeUnsigned128(0, 1);
            r.value.exponent = FAR_EXPONENT;
            break;
        case EVALUATION_UNDERFLOW:
            r.value.coefficient = makeUnsigned128(0, 1);
            r.value.exponent = -FAR_EXPONENT;
            break;
        default: {
            UnsignedInt128 c;
            int q;
            bool ok = leadingDecimalDigits(&a, n, x, k, &c, &q);
            if (a.overflowed) {
                continue;
            }
            last.value.coefficient = c;
            last.value.exponent = clampExponent(q);
            if (!ok) {
                continue;
            }
            r.value.coefficient = c;
            r.value.exponent = q;
            break;
        }
        }
        r.value.exponent = clampExponent(r.value.exponent);
        return r;
    }
}

// MARK: - pown and compound

// multiPrecisionPown128 is Go's mp_pown128.
UnroundedResult multiPrecisionPown128(UnpackedDecimal x, int64_t n) {
    bool neg = x.negative && (n & 1) != 0;
    if (n == 0) {
        return oneResult();
    }
    if (isZeroOperand(x)) {
        if (n < 0) {
            return infinityResult(neg);
        }
        return zeroResult(neg, multiplyExponent(x.exponent, n));
    }
    if (x.kind == UNPACKED_INFINITY) {
        if (n < 0) {
            return zeroResult(neg, 0);
        }
        return infinityResult(neg);
    }
    int e;
    UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
    UnsignedInt128 N;
    int64_t exp;
    if (exactPower(c, e, n, &N, &exp)) {
        return exactResult(neg, N, exp, multiplyExponent(x.exponent, n));
    }
    EvaluationKind op = (n <= MAX_POWER_BY_SQUARING && n >= -MAX_POWER_BY_SQUARING)
                            ? EVALUATE_POWER_BY_SQUARING
                            : EVALUATE_POWER_BY_LOG;
    UnpackedDecimal none = {UNPACKED_FINITE, false, {0, 0}, 0};
    Evaluation v = {.kind = op, .baseCoefficient = c, .baseExponent = e, .power = n};
    return evaluateWithRisingPrecision(neg, none, &v);
}

// multiPrecisionCompound128 is Go's mp_compound128.
UnroundedResult multiPrecisionCompound128(UnpackedDecimal x, int64_t n) {
    if (x.kind == UNPACKED_NAN) {
        return oneResult(); // n is 0
    }
    if (x.kind == UNPACKED_INFINITY) {
        if (x.negative) {
            return nanResult();
        }
        if (n == 0) {
            return oneResult();
        }
        if (n < 0) {
            return zeroResult(false, 0);
        }
        return infinityResult(false);
    }
    if (isZeroOperand(x) || n == 0) {
        if (x.negative && !isZeroOperand(x)) {
            int e;
            UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
            if (!isBelowOne(c, e) && !isExactlyOne(c, e)) {
                return nanResult(); // x < -1, even for n = 0
            }
        }
        return oneResult();
    }
    int e;
    UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
    if (x.negative && !isBelowOne(c, e)) {
        if (!isExactlyOne(c, e)) {
            return nanResult(); // x < -1
        }
        if (n < 0) {
            return infinityResult(false); // 0^n, a division by zero
        }
        // An exact zero: the preferred exponent floor(n * min(0, Q(x))) (IEEE
        // 754-2019 9.2.2). Go returns +0E+0 here; fixed there too.
        return zeroResult(false, multiplyExponent(minInt(x.exponent, 0), n));
    }
    UnsignedInt128 b;
    int eb;
    bool shortB = onePlusOperand(x, &b, &eb);
    UnpackedDecimal none = {UNPACKED_FINITE, false, {0, 0}, 0};
    if (shortB) {
        UnsignedInt128 N;
        int64_t exp;
        if (exactPower(b, eb, n, &N, &exp)) {
            return exactResult(false, N, exp, multiplyExponent(minInt(x.exponent, 0), n));
        }
    }
    if (shortB && n <= MAX_POWER_BY_SQUARING && n >= -MAX_POWER_BY_SQUARING) {
        Evaluation v = {.kind = EVALUATE_POWER_BY_SQUARING, .baseCoefficient = b, .baseExponent = eb, .power = n};
        return evaluateWithRisingPrecision(false, none, &v);
    }
    if (shortB || e < 0) {
        Evaluation v = {.kind = EVALUATE_COMPOUND_BY_LOG, .power = n, .compoundOperand = x};
        return evaluateWithRisingPrecision(false, none, &v);
    }
    // x is 10^37 or more: the result is x^n, a little more or less of it.
    UnsignedInt128 N = {0, 0};
    int64_t exp = 0;
    bool exact = exactPower(c, e, n, &N, &exp);
    uint64_t an = (n < 0) ? (uint64_t)(-n) : (uint64_t)n;
    int bit = bitLength64(an) + 1 - 3 * (decimalDigitCount128(c) - 1 + e);
    UnpackedDecimal near = {UNPACKED_FINITE, false, N, clampExponent(exp)};
    Evaluation v = {.kind = EVALUATE_COMPOUND_OF_HUGE, .baseCoefficient = c, .baseExponent = e, .power = n,
                    .compoundOperand = x, .farBit = bit, .farExact = exact};
    return evaluateWithRisingPrecision(false, near, &v);
}

// MARK: - exp, exp10, log, log10, rootn and pow

// rootUnsigned128 (Go's rootU) returns the integer u with u^n == a, if there is one, for n >= 1.
static bool rootUnsigned128(UnsignedInt128 a, unsigned n, UnsignedInt128 *root) {
    if (n == 1 || isOneUnsigned128(a)) {
        *root = a;
        return true;
    }
    if (n >= 128) {
        return false; // 2^128 is too large already
    }
    // The root has at most ceil(128/n) bits; find it a bit at a time.
    UnsignedInt128 u = {0, 0};
    for (int b = (127 / (int)n + 1) - 1; b >= 0; b--) {
        UnsignedInt128 t = u;
        if (b >= 64) {
            t.hi |= (uint64_t)1 << (b - 64);
        } else {
            t.lo |= (uint64_t)1 << b;
        }
        bool ok;
        UnsignedInt128 p = powerUnsigned128(t, n, &ok);
        if (ok && compareUnsigned128(p, a) <= 0) {
            u = t;
        }
    }
    bool ok;
    UnsignedInt128 p = powerUnsigned128(u, n, &ok);
    *root = u;
    return ok && compareUnsigned128(p, a) == 0;
}

// divideUnsigned128ByPowerOfTen (Go's divPow10U) returns a / 10^k truncated, for k in [0, 38], and
// whether the division is exact.
static UnsignedInt128 divideUnsigned128ByPowerOfTen(UnsignedInt128 a, int k, bool *exact) {
    *exact = true;
    while (k > 0) {
        int j = minInt(k, 19);
        uint64_t r;
        udiv128by64_pow10(a.hi, a.lo, j, &a.hi, &a.lo, &r);
        *exact = *exact && r == 0;
        k -= j;
    }
    return a;
}

// floorDivide (Go's floorDiv) returns the floor of a/b.
static int64_t floorDivide(int64_t a, int64_t b) {
    int64_t q = a / b;
    if (a % b != 0 && (a < 0) != (b < 0)) {
        q--;
    }
    return q;
}

// operandBitsAbove returns a b with |c * 10^e| < 2^b for c not zero: for |x| below 1 it is
// at most a few bits above log2|x|.
static int operandBitsAbove(UnsignedInt128 c, int e) {
    int64_t s = (int64_t)decimalDigitCount128(c) + e; // |x| < 10^s
    if (s > 0) {
        return (int)minInt64(s * 4, FAR_EXPONENT);
    }
    return (int)maxInt64(s * 332 / 100, -4 * (int64_t)FAR_EXPONENT) + 1; // 332/100 < log2(10)
}

static const UnpackedDecimal NO_NEAR = {UNPACKED_FINITE, false, {0, 0}, 0};

// multiPrecisionExp128 is Go's expDec, for a finite x other than zero.
UnroundedResult multiPrecisionExp128(UnpackedDecimal x) {
    int e;
    UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
    Evaluation v = {.kind = EVALUATE_EXP, .baseCoefficient = c, .baseExponent = e, .negative = x.negative};
    return evaluateWithRisingPrecision(false, NO_NEAR, &v);
}

// multiPrecisionExp10_128 returns 10^x, for a finite x other than zero with |x| < 10^6. Not in Go:
// an integer x gives 1 * 10^x exactly; any other x an irrational value.
UnroundedResult multiPrecisionExp10_128(UnpackedDecimal x) {
    int e;
    UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
    if (e >= 0) {
        int64_t k = (int64_t)c.lo * (int64_t)powerOfTen128(e).lo; // below 10^6
        return exactResult(false, makeUnsigned128(0, 1), x.negative ? -k : k, x.negative ? -k : k);
    }
    Evaluation v = {.kind = EVALUATE_EXP10, .baseCoefficient = c, .baseExponent = e, .negative = x.negative};
    return evaluateWithRisingPrecision(false, NO_NEAR, &v);
}

// multiPrecisionLog128 is Go's logDec, for a finite x above zero.
UnroundedResult multiPrecisionLog128(UnpackedDecimal x, bool base10) {
    int e;
    UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
    if (isOneUnsigned128(c) && (base10 || e == 0)) {
        // The logarithm of 1 is 0, and log10 of 10^e is e. No other logarithm is rational.
        int64_t a = (e < 0) ? -(int64_t)e : e;
        return exactResult(e < 0, makeUnsigned128(0, (uint64_t)a), 0, 0);
    }
    Evaluation v = {.kind = base10 ? EVALUATE_LOG10 : EVALUATE_LOG, .baseCoefficient = c, .baseExponent = e};
    return evaluateWithRisingPrecision(isBelowOne(c, e), NO_NEAR, &v);
}

// multiPrecisionExp2_128 returns 2^x, for a finite x that is not a whole number, with |x| < 10^6
// (Go's expBaseDec with base 2, whose whole numbers are pown). 2^(p/q) for q > 1 is irrational.
UnroundedResult multiPrecisionExp2_128(UnpackedDecimal x) {
    int e;
    UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
    Evaluation v = {.kind = EVALUATE_EXP2, .baseCoefficient = c, .baseExponent = e, .negative = x.negative};
    return evaluateWithRisingPrecision(false, NO_NEAR, &v);
}

// powerOfTwoExponent reports whether c * 10^e, c without trailing zeros, is 2^k, and sets *k.
static bool powerOfTwoExponent(UnsignedInt128 c, int e, int *k) {
    if (e == 0 && (c.hi & (c.hi - (c.lo == 0))) == 0 && ((c.hi == 0) ? (c.lo & (c.lo - 1)) == 0 : c.lo == 0)) {
        *k = bitLengthUnsigned128(c) - 1;
        return true;
    }
    if (e < 0 && -e <= 55) { // 2^e = 5^-e * 10^e
        bool ok;
        UnsignedInt128 p = powerUnsigned128(makeUnsigned128(0, 5), (unsigned)-e, &ok);
        if (ok && compareUnsigned128(p, c) == 0) {
            *k = e;
            return true;
        }
    }
    return false;
}

// multiPrecisionLog2_128 is Go's log2Dec, for a finite x above zero. Only a power of two, 2^k,
// has a rational log2, k.
UnroundedResult multiPrecisionLog2_128(UnpackedDecimal x) {
    int e, k;
    UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
    if (powerOfTwoExponent(c, e, &k)) {
        return exactResult(k < 0, makeUnsigned128(0, (uint64_t)((k < 0) ? -(int64_t)k : k)), 0, 0);
    }
    Evaluation v = {.kind = EVALUATE_LOG2, .baseCoefficient = c, .baseExponent = e};
    return evaluateWithRisingPrecision(isBelowOne(c, e), NO_NEAR, &v);
}

// multiPrecisionLogOnePlus128 returns ln(1 + x), log2(1 + x) or log10(1 + x) (base 0, 2 or 10),
// for a finite x above -1 and not zero. Not in Go. Only 1 + x = 2^k or 10^k gives a rational
// result, k; and 1 + x is then a short decimal.
UnroundedResult multiPrecisionLogOnePlus128(UnpackedDecimal x, int base) {
    UnsignedInt128 b;
    int eb;
    if (base != 0 && onePlusOperand(x, &b, &eb)) {
        int64_t k = 0;
        bool exact = false;
        if (base == 10) {
            exact = isOneUnsigned128(b); // 10^eb, eb not 0 as x is not 0
            k = eb;
        } else if (eb == 0 && !isOneUnsigned128(b) && (b.hi & (b.hi - (b.lo == 0))) == 0 &&
                   ((b.hi == 0) ? (b.lo & (b.lo - 1)) == 0 : b.lo == 0)) {
            exact = true; // 2^k, k > 0
            k = bitLengthUnsigned128(b) - 1;
        } else if (eb < 0 && -eb <= 55) {
            bool ok;
            UnsignedInt128 p = powerUnsigned128(makeUnsigned128(0, 5), (unsigned)-eb, &ok);
            exact = ok && compareUnsigned128(p, b) == 0; // 5^-eb * 10^eb = 2^eb
            k = eb;
        }
        if (exact) {
            return exactResult(k < 0, makeUnsigned128(0, (uint64_t)((k < 0) ? -k : k)), 0, 0);
        }
    }
    int e;
    UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
    // The number a result just above or below is: x for a tiny x (base e), k for x = 10^k (base 10).
    UnpackedDecimal near = {UNPACKED_FINITE, false, c, e};
    int64_t tenPower = 0;
    if (base == 10 && !x.negative && isOneUnsigned128(c) && e > 0) {
        tenPower = e;
        near = (UnpackedDecimal){UNPACKED_FINITE, false, makeUnsigned128(0, (uint64_t)e), 0};
    }
    Evaluation v = {.kind = EVALUATE_LOG_ONE_PLUS, .compoundOperand = x, .logBase = base,
                    .operandBitsAbove = operandBitsAbove(c, e), .tenPower = tenPower};
    return evaluateWithRisingPrecision(x.negative, near, &v);
}

// multiPrecisionExpMinusOne128 returns e^x - 1, 2^x - 1 or 10^x - 1 (base 0, 2 or 10), for a
// finite x other than zero with |x| < 10^6 (Go's expm1Dec). Only 2^k - 1 and 10^k - 1 for an
// integer k are rational.
UnroundedResult multiPrecisionExpMinusOne128(UnpackedDecimal x, int base) {
    bool base10 = base == 10;
    int e;
    UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
    if (base == 2 && e >= 0) {
        // 2^k - 1, k = +-c * 10^e below 10^6 in size: exact when short enough. For k > 0 it is
        // 2^k - 1, odd; for k < 0 it is -(1 - 2^k) = -(10^-k - 5^-k) * 10^k, ending in a 5.
        int64_t k = (int64_t)c.lo * (int64_t)powerOfTen128(e).lo;
        if (!x.negative && k <= 127) {
            UnsignedInt128 p = (k >= 64) ? makeUnsigned128((uint64_t)1 << (k - 64), 0)
                                         : makeUnsigned128(0, (uint64_t)1 << k);
            return exactResult(false, subtractUnsigned128(p, makeUnsigned128(0, 1)), 0, 0);
        }
        if (x.negative && k <= 38) {
            bool ok;
            UnsignedInt128 five = powerUnsigned128(makeUnsigned128(0, 5), (unsigned)k, &ok);
            return exactResult(true, subtractUnsigned128(powerOfTen128((int)k), five), -k, 0);
        }
    }
    if (base10 && e >= 0) {
        int64_t k = (int64_t)c.lo * (int64_t)powerOfTen128(e).lo; // 0 < |k| < 10^6
        UnsignedInt128 nines = subtractUnsigned128(powerOfTen128((int)minInt64(k, 37)), makeUnsigned128(0, 1));
        if (x.negative) {
            // 10^-|k| - 1 = -(0.99...9, |k| nines)
            if (k <= 37) {
                return exactResult(true, nines, -k, -k);
            }
            nines = subtractUnsigned128(powerOfTen128(37), makeUnsigned128(0, 1));
            return (UnroundedResult){{UNPACKED_FINITE, true, nines, -37}, true};
        }
        if (k <= 37) {
            return exactResult(false, nines, 0, 0); // 99...9, k nines
        }
        return (UnroundedResult){{UNPACKED_FINITE, false, nines, clampExponent(k - 37)}, true};
    }
    // The number a result just above or below is: x for a tiny x (base e), else 1 (b^x - 1 for a
    // large negative x is -1 and a little).
    UnpackedDecimal near = NO_NEAR;
    if (base == 0 && isBelowOne(c, e)) {
        near = (UnpackedDecimal){UNPACKED_FINITE, false, c, e};
    }
    Evaluation v = {.kind = EVALUATE_EXP_MINUS_ONE, .baseCoefficient = c, .baseExponent = e,
                    .negative = x.negative, .logBase = base,
                    .operandBitsAbove = operandBitsAbove(c, e)};
    return evaluateWithRisingPrecision(x.negative, near, &v);
}

// multiPrecisionRootn128 is Go's rootnDec, for a finite x other than zero, n not zero, and x
// above zero unless n is odd.
UnroundedResult multiPrecisionRootn128(UnpackedDecimal x, int64_t n) {
    bool neg = x.negative && (n & 1) != 0;
    int e;
    UnsignedInt128 c = stripOperandTrailingZeros(x, &e);
    uint64_t a = (n < 0) ? (uint64_t)0 - (uint64_t)n : (uint64_t)n;
    if (e == 0 || (a <= FAR_EXPONENT && (int64_t)e % (int64_t)a == 0)) {
        // The root is rational only if c is an nth power and the exponent a multiple of n: c
        // has no trailing zeros, so neither has an nth power it might be.
        UnsignedInt128 u;
        if (rootUnsigned128(c, (a > 128) ? 128u : (unsigned)a, &u)) {
            int64_t sgn = (n < 0) ? -1 : 1;
            int q = (e != 0) ? e / (int)a : 0;
            UnsignedInt128 N;
            int64_t exp;
            if (exactPower(u, q, sgn, &N, &exp)) {
                return exactResult(neg, N, exp, floorDivide(x.exponent, n));
            }
        }
    }
    Evaluation v = {.kind = EVALUATE_ROOTN, .baseCoefficient = c, .baseExponent = e, .power = n};
    return evaluateWithRisingPrecision(neg, NO_NEAR, &v);
}

// preferredPowerExponent (Go's prefPow) returns floor(y * q), the preferred exponent of an exact
// x^y where q is the exponent of x, limited to +-farExp.
static int64_t preferredPowerExponent(UnpackedDecimal y, int q) {
    int64_t a = q;
    bool neg = y.negative != (a < 0);
    if (a < 0) {
        a = -a;
    }
    bool ok;
    UnsignedInt128 m = multiplyUnsigned128(y.coefficient, makeUnsigned128(0, (uint64_t)a), &ok);
    bool exact = true;
    if (ok && isZeroUnsigned128(m)) {
        // 0
    } else if (!ok || (y.exponent > 0 && !isZeroUnsigned128(m) &&
                       (y.exponent > 7 || m.hi != 0 || m.lo >= FAR_EXPONENT))) {
        m = makeUnsigned128(0, FAR_EXPONENT);
    } else if (y.exponent > 0) {
        m = multiplyUnsigned128(m, powerOfTen128(y.exponent), &ok);
    } else if (y.exponent < -38) {
        exact = isZeroUnsigned128(m);
        m = makeUnsigned128(0, 0);
    } else if (y.exponent < 0) {
        m = divideUnsigned128ByPowerOfTen(m, -y.exponent, &exact);
    }
    int64_t v = FAR_EXPONENT;
    if (m.hi == 0 && m.lo < FAR_EXPONENT) {
        v = (int64_t)m.lo;
    }
    if (neg) {
        v = -v;
        if (!exact) {
            v--;
        }
    }
    return v;
}

// multiPrecisionPow128 is Go's powDec, from the point where x is finite and not zero, positive
// unless y is an integer, and y is finite, not zero, and not an integer within +-2^62 (those go to
// pown, as in Go).
int64_t multiPrecisionPreferredPowerExponent(UnpackedDecimal y, int q) { return preferredPowerExponent(y, q); }

UnroundedResult multiPrecisionPow128(UnpackedDecimal x, UnpackedDecimal y) {
    int ex, ey;
    UnsignedInt128 cx = stripOperandTrailingZeros(x, &ex), cy = stripOperandTrailingZeros(y, &ey);
    bool yInt = ey >= 0, yOdd = ey == 0 && (cy.lo & 1) != 0;
    if (yInt && ey <= 18) {
        bool fits;
        UnsignedInt128 v = multiplyUnsigned128(cy, powerOfTen128(ey), &fits);
        if (fits && v.hi == 0 && v.lo < ((uint64_t)1 << 62)) {
            int64_t yn = (int64_t)v.lo;
            return multiPrecisionPown128(x, y.negative ? -yn : yn);
        }
    }
    bool neg = x.negative && yOdd;
    int64_t pref = preferredPowerExponent(y, x.exponent);
    if (isOneUnsigned128(cx)) {
        // x is 10^ex, and x^y is 10^(ex * y): exact if that exponent is an integer, and
        // irrational if not.
        int64_t a = (ex < 0) ? -(int64_t)ex : ex;
        if (a == 0) {
            return exactResult(neg, makeUnsigned128(0, 1), 0, pref); // |x| is 1
        }
        bool ok;
        UnsignedInt128 m = multiplyUnsigned128(cy, makeUnsigned128(0, (uint64_t)a), &ok);
        if (ey > 0) {
            m = makeUnsigned128(0, FAR_EXPONENT);
            ok = true;
        } else if (ey < 0) {
            ok = ok && -ey <= 38;
            if (ok) {
                m = divideUnsigned128ByPowerOfTen(m, -ey, &ok);
            }
        }
        if (ok) {
            int64_t exp = FAR_EXPONENT;
            if (m.hi == 0 && m.lo < FAR_EXPONENT) {
                exp = (int64_t)m.lo;
            }
            if ((ex < 0) != y.negative) {
                exp = -exp;
            }
            return exactResult(neg, makeUnsigned128(0, 1), exp, pref);
        }
    } else if (!yInt) {
        // y is p/q in lowest terms with q > 1 a divisor of 10^-ey, and x^y is rational only if
        // x is the qth power of a rational: cx = u^q and q divides ex. Then x^y = (u *
        // 10^(ex/q))^p.
        int v2 = 0, v5 = 0;
        for (UnsignedInt128 t = cy;; v5++) {
            uint64_t r;
            UnsignedInt128 q = divideUnsigned128ByWord(t, 5, &r);
            if (r != 0) {
                break;
            }
            t = q;
        }
        v2 = (cy.lo != 0) ? ctz_int_64((int64_t)cy.lo) : 64 + ctz_int_64((int64_t)cy.hi);
        int a = (int)maxInt64(-ey - v2, 0), b = (int)maxInt64(-ey - v5, 0);
        if (a <= 6 && b <= 2) {
            int64_t q = (int64_t)1 << a;
            for (int i = 0; i < b; i++) {
                q *= 5;
            }
            UnsignedInt128 u;
            if (q <= 127 && (int64_t)ex % q == 0 && rootUnsigned128(cx, (unsigned)q, &u)) {
                // p = cy / (2^(-ey-a) * 5^(-ey-b)), an exact division.
                UnsignedInt128 p = cy;
                unsigned s = (unsigned)(-ey - a);
                if (s >= 64) {
                    p = makeUnsigned128(0, p.hi >> (s - 64));
                } else if (s > 0) {
                    p = makeUnsigned128(p.hi >> s, (p.lo >> s) | (p.hi << (64 - s)));
                }
                for (int i = -ey - b; i > 0; i--) {
                    uint64_t r;
                    p = divideUnsigned128ByWord(p, 5, &r);
                }
                if (p.hi == 0 && p.lo <= ((uint64_t)1 << 31)) {
                    int64_t pn = (int64_t)p.lo;
                    if (y.negative) {
                        pn = -pn;
                    }
                    UnsignedInt128 N;
                    int64_t exp;
                    if (exactPower(u, (int)((int64_t)ex / q), pn, &N, &exp)) {
                        return exactResult(false, N, exp, pref);
                    }
                }
            }
        }
    }
    Evaluation v = {.kind = EVALUATE_POW, .baseCoefficient = cx, .baseExponent = ex, .negative = y.negative,
                    .exponentCoefficient = cy, .exponentExponent = ey};
    return evaluateWithRisingPrecision(neg, NO_NEAR, &v);
}

// MARK: - To and from decimal128

UnpackedDecimal unpackedFromD128(D128 x) {
    UnpackedDecimal d = {UNPACKED_FINITE, d128_signFlag(x), {0, 0}, 0};
    if (d128_isInfinite(x)) {
        d.kind = UNPACKED_INFINITY;
        return d;
    }
    U128 c = d128_u128(x);
    d.coefficient.lo = (uint64_t)c.dw0;
    d.coefficient.hi = (uint64_t)c.dw1;
    d.exponent = d128_qExp(x);
    return d;
}

D128 roundUnroundedResult_ctxnull(UnroundedResult r, Round rounding, Context *ctxnull) {
    U128 c = fromLoHi_128_64x64((int64_t)r.value.coefficient.lo, (int64_t)r.value.coefficient.hi);
    return finalize_128_ctxnull(r.value.negative, r.value.exponent, c, r.sticky ? RESIDUE_LT_HALF : RESIDUE_EXACT,
                                rounding, ctxnull);
}

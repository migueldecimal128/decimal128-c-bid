// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "IntegerParsePrint.h"

#include "Ascii4Digits.h"  // storeAscii4Digits
#include "D128Constants.h" // ascii_0
#include "Tier0.h"         // ushr_64_64, umulHi_64_64x64, hi32_64
#include "Verify.h"

// Magic reciprocals for division by powers of 10.
static const int64_t M_U64_DIV_1E4 = INT64_C(0x346DC5D63886594B);
static const int S_U64_DIV_1E4_HI = 11;
static const int64_t M_U64_DIV_1E8 = (int64_t)0xABCC77118461CEFDULL;
static const int S_U64_DIV_1E8_HI = 26;
static const int64_t DIVISOR_1E8 = INT64_C(100000000);

// Signed dword arithmetic here is intended to wrap; -fwrapv (see top-level
// CMakeLists) makes signed +/-/* overflow defined two's-complement wrapping,
// matching Swift's &*/&-. The one place a value can legitimately exceed the
// signed range (the q1<<32 low-limb recombine in renderU128) is spelled as an
// unsigned shift, which is defined everywhere independent of -fwrapv.

static void render8DigitsBeforeIndex(int64_t dw, uint8_t *ascii, int offMaxx);

void uIntToASCII(int digitPrintCount, int u, uint8_t *ascii, int off) {
    verify("", u >= 0);
    u64ToASCII(digitPrintCount, (int64_t)u, ascii, off);
}

void u64ToASCII(int digitPrintCount, int64_t value, uint8_t *ascii, int off) {
    int digitsRemaining = digitPrintCount;
    int ich = off + digitsRemaining;
    int64_t t = value;
    while (digitsRemaining >= 8) {
        int64_t q = ushr_64_64(umulHi_64_64x64(t, M_U64_DIV_1E8), S_U64_DIV_1E8_HI);
        int64_t r = t - q * DIVISOR_1E8;
        t = q;
        render8DigitsBeforeIndex(r, ascii, ich);
        ich -= 8;
        digitsRemaining -= 8;
    }
    if (digitsRemaining > 0) {
        renderTailDigitsBeforeIndex(digitsRemaining, t, ascii, ich);
    }
}

void renderU128(int digitPrintCount, U128 value, uint8_t *ascii, int off) {
    int64_t hi = value.dw1;
    int64_t lo = value.dw0;
    int ich = off + digitPrintCount;
    int remainingDigitCount = digitPrintCount;
    const int64_t mask32 = INT64_C(0xFFFFFFFF);

    while (hi != 0) {
        // Schoolbook division of (hi, lo) by 1e8, eight digits at a time.
        int64_t q2 = ushr_64_64(umulHi_64_64x64(hi, M_U64_DIV_1E8), S_U64_DIV_1E8_HI);
        int64_t r2 = hi - q2 * DIVISOR_1E8;
        int64_t s2 = (r2 << 32) | hi32_64(lo);
        int64_t q1 = ushr_64_64(umulHi_64_64x64(s2, M_U64_DIV_1E8), S_U64_DIV_1E8_HI);
        int64_t r1 = s2 - q1 * DIVISOR_1E8;
        int64_t s1 = (r1 << 32) | (lo & mask32);
        int64_t q0 = ushr_64_64(umulHi_64_64x64(s1, M_U64_DIV_1E8), S_U64_DIV_1E8_HI);
        int64_t r0 = s1 - q0 * DIVISOR_1E8;

        // q1 can occupy the top half of 32 bits, so q1<<32 may exceed the
        // signed range: assemble the low limb with an unsigned (logical) shift.
        lo = (int64_t)(((uint64_t)q1 << 32) + (uint64_t)q0);
        hi = q2;
        render8DigitsBeforeIndex(r0, ascii, ich);
        ich -= 8;
        remainingDigitCount -= 8;
    }
    while (remainingDigitCount >= 8) {
        int64_t q = ushr_64_64(umulHi_64_64x64(lo, M_U64_DIV_1E8), S_U64_DIV_1E8_HI);
        int64_t r = lo - q * DIVISOR_1E8;
        lo = q;
        render8DigitsBeforeIndex(r, ascii, ich);
        ich -= 8;
        remainingDigitCount -= 8;
    }
    if (remainingDigitCount > 0) {
        renderTailDigitsBeforeIndex(remainingDigitCount, lo, ascii, ich);
    }
}

// Writes the 8 digits of dw < 1e8 to ascii[offMaxx - 8 .. offMaxx - 1]: two
// storeAscii4Digits stores.
static void render8DigitsBeforeIndex(int64_t dw, uint8_t *ascii, int offMaxx) {
    int64_t abcd = ushr_64_64(umulHi_64_64x64(dw, M_U64_DIV_1E4), S_U64_DIV_1E4_HI);
    int64_t efgh = dw - abcd * 10000;
    storeAscii4Digits(ascii + offMaxx - 8, (uint64_t)abcd);
    storeAscii4Digits(ascii + offMaxx - 4, (uint64_t)efgh);
}

void renderTailDigitsBeforeIndex(int renderDigitCount, int64_t value, uint8_t *ascii, int offMaxx) {
    int64_t t = value;
    int remainingDigitCount = renderDigitCount;
    int ib = offMaxx;
    uint8_t z = ascii_0;

    while (remainingDigitCount >= 4) {
        int64_t t0 = ushr_64_64(umulHi_64_64x64(t, M_U64_DIV_1E4), S_U64_DIV_1E4_HI);
        int64_t abcd = t - t0 * 10000;
        t = t0;
        storeAscii4Digits(ascii + ib - 4, (uint64_t)abcd);
        ib -= 4;
        remainingDigitCount -= 4;
    }
    while (remainingDigitCount > 0) {
        int64_t divTen = ushr_64_64(t * INT64_C(0xCCCCCCCD), 35);
        uint8_t digit = (uint8_t)(t - divTen * 10);
        ib -= 1;
        ascii[ib] = (uint8_t)(z + digit);
        t = divTen;
        remainingDigitCount -= 1;
    }
}

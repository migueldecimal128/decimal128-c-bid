// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaDialect.h"

#include <string.h>

#include "D128CodecBid.h" // d128_from_bid128
#include "D128CodecDpd.h" // d128_from_dpd128
#include "D128Parse.h"    // d128_parse, d128_parseOrNaN
#include "RosettaText.h"  // rt_hasPrefix
#include "U128Arith.h"    // fromLoHi_128_64x64
#include "Verify.h"

// MARK: - Hex operand decoders
//
// These live in the harness (not Core): they parse the corpus's embedded wire
// patterns. Ported from the Swift Tests' bid128ParseIntelHex /
// dpd128ParseDecTestHex.

// Read 16 hex digits at chars[off..off+16) into *out. false on any non-hex.
static bool parseHex16(const char *chars, int off, int64_t *out) {
    int64_t dw = 0;
    int i = 0;
    while (i < 16) {
        char ch = chars[off + i];
        int64_t nib;
        if (ch >= '0' && ch <= '9') {
            nib = ch - '0';
        } else if (ch >= 'A' && ch <= 'F') {
            nib = ch - 'A' + 10;
        } else if (ch >= 'a' && ch <= 'f') {
            nib = ch - 'a' + 10;
        } else {
            return false;
        }
        dw = (int64_t)(((uint64_t)dw << 4) | (uint64_t)nib);
        i += 1;
    }
    *out = dw;
    return true;
}

bool rd_parseBidHex(const char *s, U128 *out) {
    size_t n = strlen(s);
    if (n != 34 && n != 35) { return false; }
    if (s[0] != '[' || s[n - 1] != ']') { return false; }
    int hiStart, loStart;
    if (n == 35) {
        // Comma-separated form: comma at index 17 (after '[' + 16 hex chars).
        if (s[17] != ',') { return false; }
        hiStart = 1;
        loStart = 18;
    } else {
        hiStart = 1;
        loStart = 17;
    }
    int64_t hi, lo;
    if (!parseHex16(s, hiStart, &hi)) { return false; }
    if (!parseHex16(s, loStart, &lo)) { return false; }
    *out = fromLoHi_128_64x64(lo, hi);
    return true;
}

bool rd_parseDpdHex(const char *s, U128 *out) {
    if (strlen(s) != 33) { return false; }
    if (s[0] != '#') { return false; }
    int64_t hi, lo;
    if (!parseHex16(s, 1, &hi)) { return false; }
    if (!parseHex16(s, 17, &lo)) { return false; }
    *out = fromLoHi_128_64x64(lo, hi);
    return true;
}

static D128 decodeDPD(const char *s) {
    U128 dpd;
    bool ok = rd_parseDpdHex(s, &dpd);
    demand("could not parse DPD", ok);
    return d128_from_dpd128(dpd);
}

// MARK: - Native decode
//
// Native cases are hand-authored, so all encodings are available: Q/S for the
// payload-0 NaNs, #DPD or [hex] BID for exact bit patterns, otherwise a decimal
// string (a throwaway parse -- native flags are the operation's). A malformed
// string is a loud authoring error.
static D128 decodeNative(const char *s) {
    if (strcmp(s, "Q") == 0) { return D128_QNAN0; }
    if (strcmp(s, "S") == 0) { return D128_SNAN0; }
    if (rt_hasPrefix(s, "#")) { return decodeDPD(s); }
    if (rt_hasPrefix(s, "[")) {
        U128 bid;
        bool ok = rd_parseBidHex(s, &bid);
        demand("native: malformed [hex] operand", ok);
        return d128_from_bid128(bid);
    }
    D128 d;
    bool ok = d128_parse(&d, s);
    demand("native: malformed operand/result", ok);
    return d;
}

// fptest operands/results: "Q"/"S" are the payload-0 quiet/signaling NaNs;
// everything else (including the "#"-any result, which is never value-asserted)
// goes through the parse-or-NaN path.
static D128 decodeFptest(const char *s) {
    if (strcmp(s, "Q") == 0) { return D128_QNAN0; }
    if (strcmp(s, "S") == 0) { return D128_SNAN0; }
    return d128_parseOrNaN(s);
}

// intel operands/results: "[32hex]" or "[16hex,16hex]" BID, else a decimal
// string (Quiet parse). Legacy bid64 "[16hex]" / bid32 "[8hex]" forms are
// rejected loudly (rd_parseBidHex only accepts the 128-bit widths), matching
// the Swift parseBid128's fatalError.
static D128 decodeIntel(const char *s) {
    if (rt_hasPrefix(s, "[")) {
        U128 bid;
        bool ok = rd_parseBidHex(s, &bid);
        demand("intel: not bid128 (legacy/ malformed hex)", ok);
        return d128_from_bid128(bid);
    }
    D128 d;
    bool ok = d128_parse(&d, s);
    demand("intel: malformed decimal-string operand", ok);
    return d;
}

D128 rd_decodeOperand(const char *s, Source source, Context *ctx) {
    switch (source) {
    case SRC_NATIVE:
        (void)ctx;
        return decodeNative(s);
    case SRC_DECTEST:
        if (rt_hasPrefix(s, "#")) { return decodeDPD(s); }
        {
            D128 d;
            if (d128_parse_ctx(&d, s, ctx)) { return d; }
            return D128_QNAN0;
        }
    case SRC_FPTEST:
    case SRC_CAIRO:
        (void)ctx;
        return decodeFptest(s);
    case SRC_INTEL:
        (void)ctx;
        return decodeIntel(s);
    }
    impossible("dialect: unknown source");
}

D128 rd_decodeExpectedDec(const char *s, Source source) {
    switch (source) {
    case SRC_NATIVE:
        return decodeNative(s);
    case SRC_DECTEST: {
        if (rt_hasPrefix(s, "#")) { return decodeDPD(s); }
        D128 d;
        if (d128_parse(&d, s)) { return d; }
        return D128_QNAN0;
    }
    case SRC_FPTEST:
    case SRC_CAIRO:
        return decodeFptest(s);
    case SRC_INTEL:
        return decodeIntel(s);
    }
    impossible("dialect: unknown source");
}

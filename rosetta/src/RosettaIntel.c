// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaIntel.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "Flags.h"
#include "RosettaShared.h"
#include "RosettaRender.h"
#include "RosettaText.h"
#include "Round.h"
#include "Verify.h"

static void copyField(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src);
    // A field longer than its buffer would be silently truncated: fail loudly.
    verify("corpus field longer than its buffer (raise RC_OPSTR)", n < cap);
    if (n >= cap) { n = cap - 1; }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

// A flag-register column: an optionally-0x-prefixed 1-2 hex-digit token. Tail
// attributes (`ulp=...`, `longintsize=4`, `underflow_before_only`) never match,
// so the rightmost such token is always the flag register.
static bool isHexByteToken(const char *t) {
    if (t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) { t += 2; }
    size_t n = strlen(t);
    if (n < 1 || n > 2) { return false; }
    size_t i = 0;
    while (i < n) {
        if (!isxdigit((unsigned char)t[i])) { return false; }
        i += 1;
    }
    return true;
}

static int hexByteValue(const char *t) {
    if (t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) { t += 2; }
    return (int)strtol(t, NULL, 16);
}

// Intel rounding integer -> Round. 0 ties-even, 1 toward-neg, 2 toward-pos,
// 3 toward-zero, 4 ties-away.
static Round intelRound(int r) {
    if (r == 0) { return ROUND_TIES_TO_EVEN; }
    if (r == 1) { return ROUND_TOWARD_NEGATIVE; }
    if (r == 2) { return ROUND_TOWARD_POSITIVE; }
    if (r == 3) { return ROUND_TOWARD_ZERO; }
    if (r == 4) { return ROUND_TIES_TO_AWAY; }
    impossible("intel: bad rounding integer");
}

// Intel flag byte -> canonical xuozi letters. 0x01 invalid, 0x04 divByZero,
// 0x08 overflow, 0x10 underflow, 0x20 inexact; 0x02 (unnormal) has no mapping.
static void intelFlags(int reg, char *out) {
    Flags f = flags_make();
    if (reg & 0x01) { flags_set(&f, EXC754_INVALID_OPERATION); }
    if (reg & 0x04) { flags_set(&f, EXC754_DIVISION_BY_ZERO); }
    if (reg & 0x08) { flags_set(&f, EXC754_OVERFLOW); }
    if (reg & 0x10) { flags_set(&f, EXC754_UNDERFLOW); }
    if (reg & 0x20) { flags_set(&f, EXC754_INEXACT); }
    flags_exceptionLetters(&f, out);
}

bool ic_parseLine(const char *line, RosettaCase *out) {
    // Strip a trailing "--" comment, then trim.
    char work[RC_TEXT];
    const char *dashes = strstr(line, "--");
    if (dashes != NULL) {
        size_t len = (size_t)(dashes - line);
        if (len >= sizeof work) { len = sizeof work - 1; }
        memcpy(work, line, len);
        work[len] = '\0';
    } else {
        copyField(work, sizeof work, line);
    }
    char trimmed[RC_TEXT];
    rt_trim(work, trimmed, sizeof trimmed);
    if (trimmed[0] == '\0') { return false; }

    RtTokens tokens;
    rt_splitWhitespace(trimmed, &tokens);
    if (tokens.n < 5) { return false; }

    // Stage-1 filter: only operators resources/rosetta/intel.map includes become
    // cases (excluded and out-of-scope ops are dropped here; check_rosetta.py
    // guards the partition), minus this runner's runner.exclude tokens. Resolving func first also avoids parsing excluded lines whose
    // operands/tails are out of our buffer bounds (e.g. bid128_from_string).
    int canonical = rshared_includeOp("intel", tokens.tok[0]);
    if (canonical < 0) { return false; }
    if (rshared_runnerExcludes(rshared_runner(), "intel", tokens.tok[0])) { return false; }

    // The flag register is the rightmost hex-byte token; everything after it is
    // ignored tail attributes.
    int fi = -1;
    int k = tokens.n - 1;
    while (k >= 0) {
        if (isHexByteToken(tokens.tok[k])) { fi = k; break; }
        k -= 1;
    }
    demand("intel: no flag register column", fi >= 4);
    demand("intel: too many head tokens", fi <= 6); // 5..7 head tokens

    memset(out, 0, sizeof *out);
    out->source = SRC_INTEL;
    copyField(out->text, sizeof out->text, trimmed);
    out->canonicalOp = canonical;
    copyField(out->rounding, sizeof out->rounding,
              rr_roundName(intelRound((int)strtol(tokens.tok[1], NULL, 10))));

    int numOps = 0;
    int i = 2;
    while (i <= fi - 2) {
        demand("intel: too many operands", numOps < RC_MAX_OPERANDS);
        copyField(out->operands[numOps], RC_OPSTR, tokens.tok[i]);
        numOps += 1;
        i += 1;
    }
    out->numOperands = numOps;
    demand("intel: missing operand", numOps >= 1);

    copyField(out->resultStr, sizeof out->resultStr, tokens.tok[fi - 1]);
    intelFlags(hexByteValue(tokens.tok[fi]), out->expectedFlags);

    out->hasTraps = false;
    out->traps[0] = '\0';
    return true;
}

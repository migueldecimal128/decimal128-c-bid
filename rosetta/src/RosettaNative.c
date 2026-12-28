// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaNative.h"

#include <string.h>

#include "RosettaCanonicalOp.h"
#include "RosettaRender.h"
#include "RosettaShared.h"
#include "RosettaText.h"
#include "Verify.h"

static void copyField(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src);
    if (n >= cap) { n = cap - 1; }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

bool np_parseLine(const char *line, RosettaCase *out) {
    char trimmed[RC_TEXT];
    rt_trim(line, trimmed, sizeof trimmed);
    if (trimmed[0] == '\0' || rt_hasPrefix(trimmed, "//")) { return false; }

    RtTokens tokens;
    rt_splitWhitespace(trimmed, &tokens);
    int arrow = rt_indexOf(&tokens, "->");
    demand("native: missing '->' in line", arrow >= 0);
    // op rounding op1 [op2 op3] -> result [flags]
    demand("native: need <op> <rounding> <op1...> before '->'", arrow >= 3);

    int canonicalOp = op_byName(tokens.tok[0]);
    demand("native: unknown canonical op", canonicalOp >= 0);
    // An op runner.exclude lists for this runner (by canonical op name) is not run.
    if (rshared_runnerExcludes(rshared_runner(), "native", tokens.tok[0])) { return false; }

    memset(out, 0, sizeof *out);
    out->source = SRC_NATIVE;
    copyField(out->text, sizeof out->text, trimmed);
    out->canonicalOp = canonicalOp;
    copyField(out->rounding, sizeof out->rounding, tokens.tok[1]);

    int numOps = 0;
    int k = 2;
    while (k < arrow) {
        demand("native: too many operands", numOps < RC_MAX_OPERANDS);
        copyField(out->operands[numOps], RC_OPSTR, tokens.tok[k]);
        numOps += 1;
        k += 1;
    }
    out->numOperands = numOps;

    demand("native: missing result after '->'", arrow + 1 < tokens.n);
    copyField(out->resultStr, sizeof out->resultStr, tokens.tok[arrow + 1]);

    const char *flags = (arrow + 2 < tokens.n) ? tokens.tok[arrow + 2] : "";
    rr_flagLetters(flags, out->expectedFlags, sizeof out->expectedFlags);

    out->hasTraps = false;
    out->traps[0] = '\0';
    return true;
}

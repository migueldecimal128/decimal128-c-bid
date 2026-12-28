// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaRunner.h"

#include <stdio.h>
#include <string.h>

#include "Context.h"
#include "Flags.h"
#include "RosettaCanonicalOp.h"
#include "RosettaCompare.h"
#include "RosettaDispatch.h"
#include "RosettaShared.h"
#include "RosettaRender.h"
#include "RosettaSiblings.h"

static const char *sourceName(Source s) {
    switch (s) {
    case SRC_FPTEST: return "fptest";
    case SRC_INTEL: return "intel";
    case SRC_DECTEST: return "dectest";
    case SRC_NATIVE: return "native";
    case SRC_CAIRO: return "cairo";
    }
    return "?";
}

#define FAILURE_CAP 40

// R-7 operand-count rule. Too few operands is always an error. Intel's own
// runner (readtest.c) splits a line by token count and passes each function
// only the operands it takes, so an Intel line may carry extra operands that the
// op ignores (18 nextup/nextdown lines do). Every other source must match.
static bool operandCountOK(const RosettaCase *tc) {
    int arity = op_arity(tc->canonicalOp);
    if (tc->source == SRC_INTEL) { return tc->numOperands >= arity; }
    return tc->numOperands == arity;
}

static void countSkip(RosettaOutcome *out, const char *tag) {
    out->skipped += 1;
    int i = 0;
    while (i < out->numSkipTags) {
        if (strcmp(out->skipTag[i], tag) == 0) {
            out->skipCount[i] += 1;
            return;
        }
        i += 1;
    }
    if (out->numSkipTags < ROSETTA_MAX_SKIP_TAGS) {
        out->skipTag[out->numSkipTags] = tag;
        out->skipCount[out->numSkipTags] = 1;
        out->numSkipTags += 1;
    }
}

RosettaOutcome rrun_run(const RosettaCase *cases, int n) {
    RosettaOutcome out;
    memset(&out, 0, sizeof out);
    int printed = 0;
    int i = 0;
    while (i < n) {
        const RosettaCase *tc = &cases[i];
        // Per-line vector filters (§8), from resources/rosetta/<source>.skip.
        const char *tag = rshared_skipTag(tc);
        if (tag != NULL) {
            countSkip(&out, tag);
        } else if (!operandCountOK(tc)) {
            // R-7: a malformed line is a failure naming it, never a crash or a
            // silent drop. Skip-list it (with a reason) to accept it.
            out.failed += 1;
            if (printed < FAILURE_CAP) {
                fprintf(stderr, "[%s] %s: %s\n  operand count %d does not fit arity %d\n",
                        sourceName(tc->source), op_name(tc->canonicalOp), tc->text,
                        tc->numOperands, op_arity(tc->canonicalOp));
                printed += 1;
            }
        } else {
            Flags fl = flags_make();
            Context ctx = context_make(rr_roundFromName(tc->rounding), &fl);
            DispatchResult dr = rdisp_run(tc, &ctx);
            if (!dr.supported) {
                // R-7: an included op with no dispatch arm is a failure.
                out.failed += 1;
                if (printed < FAILURE_CAP) {
                    fprintf(stderr, "[%s] %s: %s\n  no dispatch arm\n",
                            sourceName(tc->source), op_name(tc->canonicalOp), tc->text);
                    printed += 1;
                }
            } else {
                Verdict v = rcmp_reconcile(tc, &dr.observed, &dr.expected, &ctx);
                // Ladder-sibling consistency (§8, source-independent): for
                // D128-returning ops, the no-flag-sink _rnd/_tte/quiet siblings
                // must be bit-identical to the _ctx result. Additive -- it cannot
                // mask a corpus mismatch, only surface a forwarding/rounding bug.
                char sibDetail[256];
                int sibFails = 0;
                if (dr.observed.kind == RV_DEC) {
                    sibFails = rsib_check(tc, dr.observed.dec, sibDetail, sizeof sibDetail);
                }
                if (v.pass && sibFails == 0) {
                    out.passed += 1;
                } else {
                    out.failed += 1;
                    if (printed < FAILURE_CAP) {
                        const char *detail = (v.pass) ? sibDetail : v.detail;
                        fprintf(stderr, "[%s] %s: %s\n  %s\n",
                                sourceName(tc->source), op_name(tc->canonicalOp), tc->text, detail);
                        printed += 1;
                    }
                }
            }
        }
        i += 1;
    }
    return out;
}

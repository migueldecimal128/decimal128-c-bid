// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaReport.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RosettaShared.h"

#define PORT "c"

// Print one report line. With ROSETTA_REPORT_DIR set (CI), the line is
// appended to <dir>/<port>-<runner>-<source>.txt instead of going to stdout:
// opened, written whole and closed, so that runners in parallel never split
// a line. The CI step prints the totals and problems from those files.
static void emit(const char *source, const char *fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    const char *dir = getenv("ROSETTA_REPORT_DIR");
    if (dir != NULL && dir[0] != '\0') {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s-%s-%s.txt", dir, PORT, rshared_runner(), source);
        FILE *f = fopen(path, "ab");
        if (f != NULL) {
            fputs(line, f);
            fclose(f);
            return;
        }
        fprintf(stderr, "rosetta: cannot append to %s\n", path);
    }
    fputs(line, stdout);
}

static void mismatch(RosettaReport *r, const char *what, const char *file) {
    emit(r->source, "ROSETTA-MISMATCH %s %s %s %s: %s\n", PORT, rshared_runner(), r->source, file, what);
    r->mismatches += 1;
}

static void addOutcome(RosettaOutcome *t, const RosettaOutcome *o) {
    t->passed += o->passed;
    t->failed += o->failed;
    t->skipped += o->skipped;
    int i = 0;
    while (i < o->numSkipTags) {
        int k = 0;
        while (k < t->numSkipTags && strcmp(t->skipTag[k], o->skipTag[i]) != 0) { k += 1; }
        if (k == t->numSkipTags && k < ROSETTA_MAX_SKIP_TAGS) {
            t->skipTag[k] = o->skipTag[i];
            t->skipCount[k] = 0;
            t->numSkipTags += 1;
        }
        if (k < t->numSkipTags) { t->skipCount[k] += o->skipCount[i]; }
        i += 1;
    }
}

void rrep_init(RosettaReport *r, const char *source) {
    memset(r, 0, sizeof *r);
    r->source = source;
    int i = 0;
    while (i < rshared_errorCount()) {
        emit(r->source, "ROSETTA-MISMATCH %s %s shared data: %s\n", PORT, rshared_runner(), rshared_error(i));
        r->mismatches += 1;
        i += 1;
    }
}

void rrep_file(RosettaReport *r, const char *file, const RosettaOutcome *out) {
    int cases = out->passed + out->skipped + out->failed;
    emit(r->source, "ROSETTA %s %s %s %s cases=%d passed=%d skipped=%d failed=%d\n", PORT, rshared_runner(), r->source,
           file, cases, out->passed, out->skipped, out->failed);
    addOutcome(&r->total, out);
    r->cases += cases;
    if (r->numReported < RREP_MAX_FILES) {
        r->reported[r->numReported] = file;
        r->numReported += 1;
    }
    int wantCases = 0;
    int wantSkipped = 0;
    if (!rshared_expected(rshared_runner(), r->source, file, &wantCases, &wantSkipped)) {
        mismatch(r, "ran, but expected.tsv has no row", file);
    } else if (wantCases != cases || wantSkipped != out->skipped) {
        char msg[160];
        snprintf(msg, sizeof msg, "cases=%d skipped=%d, expected cases=%d skipped=%d", cases, out->skipped,
                 wantCases, wantSkipped);
        mismatch(r, msg, file);
    }
}

static bool wasReported(const char *const *files, int n, const char *file) {
    int i = 0;
    while (i < n) {
        if (strcmp(files[i], file) == 0) { return true; }
        i += 1;
    }
    return false;
}

static void checkRows(RosettaReport *r, const char *const *files, int n) {
    int rows = rshared_expectedFileCount(rshared_runner(), r->source);
    int i = 0;
    while (i < rows) {
        const char *f = rshared_expectedFile(rshared_runner(), r->source, i);
        if (!wasReported(files, n, f)) { mismatch(r, "expected.tsv row never run", f); }
        i += 1;
    }
    if (rows == 0) { mismatch(r, "expected.tsv has no rows", "-"); }
}

void rrep_finish(RosettaReport *r) {
    emit(r->source, "ROSETTA %s %s %s TOTAL cases=%d passed=%d skipped=%d failed=%d\n", PORT, rshared_runner(), r->source,
           r->cases, r->total.passed, r->total.skipped, r->total.failed);
    // Skip reasons, sorted by tag.
    bool done[ROSETTA_MAX_SKIP_TAGS] = {false};
    int k = 0;
    while (k < r->total.numSkipTags) {
        int best = -1;
        int i = 0;
        while (i < r->total.numSkipTags) {
            if (!done[i] && (best < 0 || strcmp(r->total.skipTag[i], r->total.skipTag[best]) < 0)) { best = i; }
            i += 1;
        }
        done[best] = true;
        emit(r->source, "ROSETTA-SKIP %s %s %s %d %s\n", PORT, rshared_runner(), r->source, r->total.skipCount[best],
               r->total.skipTag[best]);
        k += 1;
    }
    checkRows(r, r->reported, r->numReported);
}

void rrep_checkSelection(RosettaReport *r, const char *const *files, int n) {
    int i = 0;
    while (i < n) {
        int c = 0;
        int s = 0;
        if (!rshared_expected(rshared_runner(), r->source, files[i], &c, &s)) {
            mismatch(r, "selected, but expected.tsv has no row", files[i]);
        }
        i += 1;
    }
    checkRows(r, files, n);
}

int rrep_exitCode(const RosettaReport *r, bool requireCases) {
    if (requireCases && r->cases == 0) {
        fprintf(stderr, "rosetta %s %s: no cases ran\n", rshared_runner(), r->source);
        return 1;
    }
    if (r->total.failed != 0) {
        fprintf(stderr, "rosetta %s %s: FAIL (failed=%d)\n", rshared_runner(), r->source, r->total.failed);
        return 1;
    }
    if (r->mismatches != 0) {
        fprintf(stderr, "rosetta %s %s: %d mismatch(es) against expected.tsv (see ROSETTA-MISMATCH)\n",
                rshared_runner(), r->source, r->mismatches);
        return 1;
    }
    return 0;
}

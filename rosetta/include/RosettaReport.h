// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_REPORT_H
#define DECIMAL128C_ROSETTA_REPORT_H

#include <stdbool.h>

#include "RosettaRunner.h"

// Rosetta -- the shared report and count check (RosettaHarnessAlignmentWorkOrder.md
// R-3, R-4). Each runner prints, per file and (except native) once per source:
//
//   ROSETTA <port> <runner> <source> <file> cases=<n> passed=<n> skipped=<n> failed=<n>
//   ROSETTA <port> <runner> <source> TOTAL cases=<n> passed=<n> skipped=<n> failed=<n>
//   ROSETTA-SKIP <port> <runner> <source> <count> <reason-tag>
//
// and checks each file against its expected.tsv row: cases and skipped must be
// exactly the expected values, and no case may fail. A file run without a row,
// or a row of this runner and source never run, is a mismatch
// (ROSETTA-MISMATCH ...). The runner is rshared_runner().

#define RREP_MAX_FILES 1024

typedef struct {
    const char *source;
    RosettaOutcome total;
    int cases;
    int mismatches;
    int numReported;
    const char *reported[RREP_MAX_FILES];
} RosettaReport;

void rrep_init(RosettaReport *r, const char *source);

// Record and print one file's outcome; check it against expected.tsv.
void rrep_file(RosettaReport *r, const char *file, const RosettaOutcome *out);

// Print the source total and its skip reasons; every expected row of this
// runner and source must have been reported.
void rrep_finish(RosettaReport *r);

// Check that `files` are exactly the expected rows of this runner and source
// (the native selection check; no cases run).
void rrep_checkSelection(RosettaReport *r, const char *const *files, int n);

// The exit code: 0 iff the shared data loaded, cases ran (unless only a
// selection was checked), nothing failed and nothing mismatched.
int rrep_exitCode(const RosettaReport *r, bool requireCases);

#endif

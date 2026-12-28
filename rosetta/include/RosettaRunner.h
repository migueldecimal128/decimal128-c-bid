// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_RUNNER_H
#define DECIMAL128C_ROSETTA_RUNNER_H

#include "RosettaCase.h"

// Rosetta -- the runner loop (Rosetta.md §7). For each RosettaCase: build the
// op context from the canonical rounding name, dispatch to the arm, reconcile
// value-by-kind and flags-by-string. An included op with no arm, or a line
// whose operand count does not fit, is a failure (R-7). Failure diagnostics are
// printed to stderr (capped). Skipped cases
// are also counted by reason tag (resources/rosetta/<source>.skip).
#define ROSETTA_MAX_SKIP_TAGS 16

typedef struct {
    int passed;
    int failed;
    int skipped;
    int numSkipTags;
    const char *skipTag[ROSETTA_MAX_SKIP_TAGS];
    int skipCount[ROSETTA_MAX_SKIP_TAGS];
} RosettaOutcome;

RosettaOutcome rrun_run(const RosettaCase *cases, int n);

#endif

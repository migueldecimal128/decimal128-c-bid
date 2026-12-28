// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_NATIVE_H
#define DECIMAL128C_ROSETTA_NATIVE_H

#include <stdbool.h>

#include "RosettaCase.h"

// Rosetta -- the native dialect / 4th source (Rosetta.md §12). A native line IS
// a printed RosettaCase:
//
//   <canonicalOp> <ROUNDING> <op1> [op2 [op3]] -> <result> [flags]
//
// born canonical (no stage-1 map), so the parse just splits the fields. The
// "is this line a case?" optional return becomes bool + out-param: false for a
// blank/`//`-comment line, true with *out filled otherwise. A non-blank but
// malformed line is a loud authoring error.
bool np_parseLine(const char *line, RosettaCase *out);

#endif

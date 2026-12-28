// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_DIALECT_H
#define DECIMAL128C_ROSETTA_DIALECT_H

#include <stdbool.h>

#include "Context.h"
#include "D128.h"
#include "RosettaCase.h"

// Rosetta -- the dialect (Rosetta.md §5). Operand/result strings are kept
// verbatim in a RosettaCase and decoded to D128 here at run time, because each
// source encodes them differently. This is the only place the per-source
// encoding still differs; dispatch and comparison are uniform.

// Decode an operand string to D128 for source. For dectest the live ctx
// accumulates parse-time flags; intel/fptest/native decode flag-free.
D128 rd_decodeOperand(const char *s, Source source, Context *ctx);

// Decode an expected result string to D128 (dectest parses on a throwaway ctx).
D128 rd_decodeExpectedDec(const char *s, Source source);

// Parse a BID-128 "[hex]" (or "[hi,lo]") string into a U128. false if malformed.
bool rd_parseBidHex(const char *s, U128 *out);

// Parse a dectest "#" + 32-hex-digit DPD string into a U128. false if malformed.
bool rd_parseDpdHex(const char *s, U128 *out);

#endif

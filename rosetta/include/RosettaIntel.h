// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_INTEL_H
#define DECIMAL128C_ROSETTA_INTEL_H

#include <stdbool.h>

#include "RosettaCase.h"

// Rosetta -- the Intel readtest.in parser (Rosetta.md §5). One Intel line:
//
//   <func> <rnd> <op1> [<op2>] [<op3>] <result> <flags-hex> [tail-attrs]
//
//   bid128_add 0 -9.E-6155 -958896965.958776E-6196 [80...] 00 ulp=0.0
//
// <rnd> is 0-4 (Intel encoding); operands/result are verbatim ([hex]BID or
// decimal); <flags-hex> is the rightmost 1-2 hex-digit column (the structured
// part ends there -- any trailing tail attributes like `ulp=`/`longintsize=` are
// ignored). A line is dropped (returns false) when it is a comment/blank or its
// operator is not in the include map (out of scope or consciously excluded).
bool ic_parseLine(const char *line, RosettaCase *out);

#endif

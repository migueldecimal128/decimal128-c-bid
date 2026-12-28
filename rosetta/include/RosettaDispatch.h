// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_DISPATCH_H
#define DECIMAL128C_ROSETTA_DISPATCH_H

#include "Context.h"
#include "RosettaCase.h"

// Rosetta -- stage-2 dispatch (Rosetta.md §6). One arm per CanonicalOp; the arm
// decodes the operands it needs (left to right, on the live ctx) and returns
// both observed and expected as a ResultValue of the same kind.
//
// Co-evolution (§5): arms light up as each Core phase delivers the operation.
// Ops without an arm yet return DispatchResult.supported == false (the runner
// counts them as skipped). When all ops are wired, a coverage meta-test will
// assert every CanonicalOp is registered (the C substitute for the Swift
// exhaustive switch).
DispatchResult rdisp_run(const RosettaCase *tc, Context *ctx);

// The fma addend for the cairo `*-` (a*b - c): -c, or c itself when c is a NaN
// (CairoVectorsWorkOrder.md D-1 (a)). Shared with the sibling check.
D128 rdisp_fmsAddend(D128 c);

#endif

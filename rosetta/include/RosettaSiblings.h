// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_SIBLINGS_H
#define DECIMAL128C_ROSETTA_SIBLINGS_H

#include <stddef.h>

#include "D128.h"
#include "RosettaCase.h"

// Rosetta -- ladder-sibling consistency (Rosetta.md §8, orthogonal).
//
// Several D128-returning ops have no-flag-sink siblings that share the `_ctx`
// op's body and differ only in whether flags are raised: the `_rnd` form
// (explicit rounding), the `_tte` form (ties-to-even only, checked only under
// ties-to-even), and the bare `quiet` form (non-rounding ops). Each, when
// applicable, must be bit-identical to the `_ctx` result; any divergence is a
// forwarding/rounding bug, caught regardless of whether the case's value/flags
// matched the corpus. Source-independent (internal consistency), so it runs for
// every source.
//
// Returns the number of sibling mismatches (0 = all bit-identical to `observed`,
// or the op has no siblings). On the first mismatch, writes a diagnostic into
// `detail` (NUL-terminated, <= detailSize). Operands are re-decoded on a
// throwaway context (siblings have no flag sink; decode is value-deterministic).
int rsib_check(const RosettaCase *tc, D128 observed, char *detail, size_t detailSize);

#endif

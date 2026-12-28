// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_INTEL_NORMALIZE_H
#define DECIMAL128C_ROSETTA_INTEL_NORMALIZE_H

#include "D128.h"

// Rosetta -- Intel expectation-normalize (Rosetta.md §8), applied to the
// *expected* value inside the relevant intel arms. The Intel corpus predates
// GDAS/IEEE 754-2019 on a few choices that change only which equivalent
// representation is "expected", not the flags; rewrite Intel's pick to the
// library's. Each function is gated on `expected` actually equaling Intel's
// pick, so non-divergent cases pass through untouched.

// Binary NaN payload: Intel first-NaN-wins -> GDAS sNaN-prefers.
D128 inorm_nanBinary(D128 op1, D128 op2, D128 expected);

// Ternary (fma) NaN payload: Intel first-NaN-wins -> GDAS sNaN-prefers, scanning
// op1, op2, op3 left to right.
D128 inorm_nanTernary(D128 op1, D128 op2, D128 op3, D128 expected);

// maxnum/minnum/maxnum_mag/minnum_mag (*Number forms): reconcile Intel with
// 754-2019. (A) exactly one sNaN -> return the *other* operand (Intel quiets the
// sNaN). (B) equal-value, different-cohort tie on finite nonzero operands ->
// recompute GDAS's sign-asymmetric cohort pick. isMax selects max vs min.
D128 inorm_number(D128 op1, D128 op2, D128 expected, bool isMax);

#endif

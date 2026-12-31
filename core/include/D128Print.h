// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128PRINT_H
#define DECIMAL128C_CORE_D128PRINT_H

// decimal128 to-string formatting. `d128_format` is the boundary entry. Its style codes
// are the canonical package-boundary values, consistent with the Int-only Core
// boundary: FORMAT_AUTO, the GDAS to-scientific form (plain when the exponent is <= 0
// and the adjusted exponent is >= -6, scientific otherwise); FORMAT_EXPONENTIAL;
// FORMAT_ENGINEERING; FORMAT_COEFFICIENT_QEXP, the raw coefficient and qExp; and
// FORMAT_INTEL_LIBBID, the text of Intel libbid's bid128_to_string.

#include "D128.h"

// Format-style selector codes for d128_format (the canonical boundary names).
#define FORMAT_AUTO 0             // GDAS to-scientific (auto plain/scientific)
#define FORMAT_EXPONENTIAL 1      // always exponential
#define FORMAT_ENGINEERING 2      // GDAS engineering (exponent multiple of 3)
#define FORMAT_COEFFICIENT_QEXP 3 // raw "coefficient E qExp" cohort form
#define FORMAT_INTEL_LIBBID 4     // bid128_to_string's text: +123E-2, +Inf, +NaN, +SNaN

// Renders `x` as text in `formatStyle`, one of the `FORMAT_*` styles. Writes into
// `out` (NUL-terminated; `out` must hold >= 64 bytes) and returns the string
// length.
int d128_format(char *out, D128 x, int formatStyle);

// d128_format's general writer, past its digit paths; the same contract. Declared here
// for the tests that compare the digit paths with it.
int renderDecimalFull(char *out, D128 x, int formatStyle);

#endif

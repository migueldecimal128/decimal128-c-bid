#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# Generates the 10^k Moller-Granlund reciprocal table of DivPow10WordReciprocal.h, k in [0, 19]:
# the normalized divisor 10^k << s (top bit set), the reciprocal floor((2^128 - 1) / d) - 2^64,
# and s.
rows = []
for k in range(20):
    t = 10 ** k
    s = 64 - t.bit_length()
    d = t << s
    v = ((1 << 128) - 1) // d - (1 << 64)
    assert d >> 63 == 1 and 0 <= v < (1 << 64)
    rows.append((d, v, s))
print("static const uint64_t POW10_WORD_DIVISOR[32] = {")
for k, (d, v, s) in enumerate(rows): print("    UINT64_C(0x%016X), // 10^%d << %d" % (d, k, s))
print("};\nstatic const uint64_t POW10_WORD_RECIPROCAL[32] = {")
for k, (d, v, s) in enumerate(rows): print("    UINT64_C(0x%016X), // 10^%d" % (v, k))
print("};\nstatic const uint8_t POW10_WORD_SHIFT[32] = {")
print("    " + ", ".join(str(s) for (d, v, s) in rows) + ",")
print("};")

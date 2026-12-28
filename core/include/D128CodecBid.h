// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128CODECBID_H
#define DECIMAL128C_CORE_D128CODECBID_H

// BID (Binary Integer Decimal) encode/decode for decimal128, plus a decimal64-BID
// decode (d128_from_bid64).
//
// Unlike DPD, BID stores the coefficient as a plain
// binary integer in the trailing significand T, with the top 3 coefficient
// bits encoded in the G combination field. There is no declet encoding.
//
// 128-bit BID layout (IEEE 754-2019 Section 3.5.2):
//   bit 127:    sign
//   bits 126..110: 17-bit G combination field (encodes biased exponent + top
//                  3 bits of coefficient, or non-finite tag)
//   bits 109..0:  110-bit trailing significand T
//
// Combination field encoding:
//   G[0:1]  = 00,01,10        Case A: exponent MSBs in G[0:9], MSD bits in G[10:12]
//   G[0:3]  = 1100,1101,1110  Case B: exponent MSBs in G[2:11], MSD bits = 100<G12>
//   G[0:4]  = 11110           Infinity
//   G[0:4]  = 11111           NaN (G[5] = signaling flag)

#include "D128.h"
#include "U128.h"

// The 128-bit BID encoding of a D128: its words (the in-memory D128 is BID128).
U128 bid128Encode(D128 d);

// A D128 from its BID128 words: the identity, a non-canonical pattern included.
// The operations read a non-canonical pattern as IEEE 754-2019 Section 3.5.2
// says (an oversized coefficient is a zero at its quantum, an oversized NaN
// payload is 0, an infinity's trailing bits are ignored).
D128 bid128Decode(int64_t bidHi, int64_t bidLo);

// A D128 from a 128-bit BID-encoded value: the words as they are (identity
// ingress; the operations read a non-canonical pattern as Section 3.5.2 says).
D128 d128_from_bid128(U128 bid);

// Encode this `D128` into a 128-bit BID-encoded value.
U128 d128_to_bid128(D128 x);

// Decode a D128 from a 64-bit BID-encoded decimal64 value.
D128 bid64Decode(int64_t bid64);

// Decode a D128 from a 64-bit BID-encoded decimal64 value.
D128 d128_from_bid64(int64_t bid64);

#endif

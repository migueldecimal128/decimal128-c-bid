// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_BENCH_LIBBID_SHIM_H
#define DECIMAL128C_BENCH_LIBBID_SHIM_H

// Minimal consumer view of Intel libbid's public API, declaring only the
// symbols the benchmark calls. This mirrors how Intel's own EXAMPLES consume
// the library (a hand-written `decimal.h` of prototypes) and sidesteps the
// bid_functions.h / bid_conf.h include tangle (bid_functions.h does NOT include
// bid_conf.h, and the prototype shapes depend on config macros).
//
// MUST be linked against a libbid.a built in the MATCHING config:
//   make CC=<cc> CALL_BY_REF=0 GLOBAL_RND=0 GLOBAL_FLAGS=0 \
//        CFLAGS_OPT="-O2"   (or -O3 / -O2 -march=native; see README)
//
// In that config every op is by value with explicit rounding + a flags
// out-pointer:  __bid128_OP(BID_UINT128 x, BID_UINT128 y,
//                           _IDEC_round rnd, _IDEC_flags *pfpsf)
//
// Exported symbols carry the `__` prefix (bid_conf.h renames bid128_add ->
// __bid128_add, etc.), so we declare the `__`-prefixed names directly.
//
// Endianness: BID_UINT128.w is {w[0]=low64, w[1]=high64} on little-endian
// (x86-64 and arm64 — both bench targets). Revisit for a big-endian build.

#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif

typedef struct __attribute__((aligned(16))) {
    uint64_t w[2]; // w[0] = low 64, w[1] = high 64
} BID_UINT128;

typedef unsigned int _IDEC_round; // 0..4; see RND_* below
typedef unsigned int _IDEC_flags; // accumulated status bits (DEC_FE_*)

// Rounding (matches BID_ROUNDING_* in bid_functions.h).
enum {
    LIBBID_RND_NEAREST_EVEN = 0,
    LIBBID_RND_DOWN         = 1,
    LIBBID_RND_UP           = 2,
    LIBBID_RND_TO_ZERO      = 3,
    LIBBID_RND_TIES_AWAY    = 4
};

// Tier-1 worked examples (extend with the rest of the pairing table).
BID_UINT128 __bid128_add (BID_UINT128 x, BID_UINT128 y, _IDEC_round, _IDEC_flags *);
BID_UINT128 __bid128_sub (BID_UINT128 x, BID_UINT128 y, _IDEC_round, _IDEC_flags *);
BID_UINT128 __bid128_mul (BID_UINT128 x, BID_UINT128 y, _IDEC_round, _IDEC_flags *);
BID_UINT128 __bid128_div (BID_UINT128 x, BID_UINT128 y, _IDEC_round, _IDEC_flags *);
BID_UINT128 __bid128_sqrt(BID_UINT128 x,               _IDEC_round, _IDEC_flags *);
BID_UINT128 __bid128_fma (BID_UINT128 x, BID_UINT128 y, BID_UINT128 z,
                          _IDEC_round, _IDEC_flags *);

// Canonical decimal string of a BID value (no rounding). Used only at
// dataset-build time to fan a value into decQuad (DPD) via decQuadFromString —
// outside the timed loop. Format e.g. "+1234567890E-5".
void __bid128_to_string(char *str, BID_UINT128 x, _IDEC_flags *);

// Parse a decimal string to BID (exact on the canonical corpus strings). Used
// only at dataset-build time to load the shared swept corpus files
// (corpus_load.hpp) — outside the timed loop.
BID_UINT128 __bid128_from_string(char *str, _IDEC_round, _IDEC_flags *);

// TODO(pairing-table): declare the remaining benchmarked ops in their
// config-correct shapes, e.g.:
//   int         __bid128_quiet_less (BID_UINT128, BID_UINT128, _IDEC_flags *);
//   BID_UINT128 __bid128_quantize   (BID_UINT128, BID_UINT128, _IDEC_round, _IDEC_flags *);
//   long long   __bid128_to_int64_xrnint (BID_UINT128, _IDEC_flags *);
//   BID_UINT128 __bid128_exp        (BID_UINT128, _IDEC_round, _IDEC_flags *);
// (compare/predicate ops take no rounding; *_to_int64_* return integers.)

#if defined(__cplusplus)
} // extern "C"
#endif

#endif

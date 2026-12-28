// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_BENCH_BRIDGE_HPP
#define DECIMAL128C_BENCH_BRIDGE_HPP

// The fair-comparison bridge: one canonical BID input set, fanned out ONCE
// (outside the timed loop) into each library's native form. libbid and
// decimal128-c are both BID in memory, so their operands are the same words,
// passed straight through.

#include <vector>

#include "bid_inputs.hpp"
#include "libbid_shim.h"

// decimal128-c is C; include its headers with C linkage. Requires C++20 for the
// designated initializers in the inline headers. If any header fails to compile
// as C++, the fallback is a thin C shim TU exposing non-inline wrappers (see
// README) — at the cost of a cross-TU call in the timed loop.
extern "C" {
#include "D128.h"
#include "Context.h"
#include "Flags.h"
#include "Round.h"
#include "D128ArithAdd.h"
#include "D128ArithSub.h"
#include "D128ArithMul.h"
#include "D128ArithDiv.h"
#include "D128ArithFma.h"
// IBM/Cowlishaw decNumber — the DPD fixed-128 peer (decQuad). See bench/README.md.
#include "decContext.h"
#include "decQuad.h"
}

// mpdecimal (libmpdec) — the arbitrary-precision peer (Stefan Krah; the library
// behind CPython's `decimal`). Manages its own C linkage via internal `extern
// "C"` guards, so it is included at file scope. See bench/README.md.
#include "mpdecimal.h"

namespace bench {

inline BID_UINT128 to_libbid(Bid128 v) { return BID_UINT128{{v.lo, v.hi}}; }

// The same BID words as to_libbid. Dwords cross as signed int64 (D29).
inline D128 to_d128(Bid128 v) { return d128_make((int64_t)v.lo, (int64_t)v.hi); }

// A libbid result as a D128: the same words.
inline D128 libbid_to_d128(BID_UINT128 v) { return d128_make((int64_t)v.w[0], (int64_t)v.w[1]); }

// decQuad context fixed to IEEE decimal128 (digits 34, Emax 6144, Emin -6143,
// ROUND_HALF_EVEN). One shared context; arithmetic only sets flags we ignore.
inline decContext* decquad_ctx() {
    static decContext ctx = [] {
        decContext c;
        decContextDefault(&c, DEC_INIT_DECIMAL128);
        return c;
    }();
    return &ctx;
}

// Fan a canonical BID value into decQuad (DPD) via its decimal string. Done once
// at dataset build (outside the timed loop), so the BID->string->decQuad round
// trip is free; it lands the exact same numeric value decQuad-side.
inline decQuad to_decquad(Bid128 v) {
    char buf[64];
    _IDEC_flags fl = 0;
    __bid128_to_string(buf, to_libbid(v), &fl);
    decQuad q;
    decQuadFromString(&q, buf, decquad_ctx());
    return q;
}

// mpdecimal context fixed to IEEE decimal128 (prec 34, Emax 6144, Emin -6143,
// ROUND_HALF_EVEN, clamp on, traps off). One shared context; the quiet `mpd_q*`
// ops take it as const and accumulate into a caller-owned status word.
inline const mpd_context_t* mpd_ctx() {
    static mpd_context_t ctx = [] {
        mpd_context_t c;
        mpd_ieee_context(&c, 128); // 128-bit interchange == IEEE decimal128
        return c;
    }();
    return &ctx;
}

// Fan a canonical BID value into an mpd_t (heap, arbitrary precision) via its
// decimal string. Done once at dataset build (outside the timed loop); the
// BID->string->mpd round trip lands the exact same numeric value. The mpd_t is
// intentionally never freed — it lives for the whole run like the dataset.
inline mpd_t* to_mpd(Bid128 v) {
    char buf[64];
    _IDEC_flags fl = 0;
    __bid128_to_string(buf, to_libbid(v), &fl);
    mpd_t* m = mpd_qnew();
    uint32_t status = 0;
    mpd_qset_string(m, buf, mpd_ctx(), &status);
    return m;
}

// Parallel native arrays for a binary op, built once from canonical inputs.
struct BinaryDataset {
    std::vector<BID_UINT128> lx, ly; // libbid operands (BID)
    std::vector<D128> dx, dy;        // decimal128-c operands (BID)
    std::vector<decQuad> qx, qy;     // decNumber operands (DPD)
    std::vector<mpd_t*> mx, my;      // mpdecimal operands (arbitrary precision)
    std::size_t size() const { return lx.size(); }
};

inline BinaryDataset make_binary_dataset(const std::vector<BinaryPair>& in) {
    BinaryDataset d;
    d.lx.reserve(in.size()); d.ly.reserve(in.size());
    d.dx.reserve(in.size()); d.dy.reserve(in.size());
    d.qx.reserve(in.size()); d.qy.reserve(in.size());
    d.mx.reserve(in.size()); d.my.reserve(in.size());
    for (const auto& p : in) {
        d.lx.push_back(to_libbid(p.first));  d.ly.push_back(to_libbid(p.second));
        d.dx.push_back(to_d128(p.first));    d.dy.push_back(to_d128(p.second));
        d.qx.push_back(to_decquad(p.first)); d.qy.push_back(to_decquad(p.second));
        d.mx.push_back(to_mpd(p.first));     d.my.push_back(to_mpd(p.second));
    }
    return d;
}

// A decimal128-c context over a caller-owned flag sink (libbid always computes
// flags, so the fair d128 pairing is the flag-accumulating `_ctx` form).
inline Context make_ctx(Flags* sink) {
    Context c;
    c.round = ROUND_TIES_TO_EVEN;
    c.flags = sink;
    return c;
}

} // namespace bench

#endif

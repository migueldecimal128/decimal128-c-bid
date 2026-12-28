// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
//
// libbid vs decimal128-c microbenchmark — SKELETON.
//
// Worked examples: Tier-1 add / mul / div, each in BOTH loop shapes for BOTH
// libraries (4 registrations per op). Extend with the rest of the op-pairing
// table (sqrt, fma, compare, Tier-2, Tier-3). See bench/README.md.
//
//   throughput  : independent ops over an indexed array
//   latency     : dependent chain (result feeds the next op's first operand)
//
// Every op result is sunk via benchmark::DoNotOptimize, or the compiler deletes
// the entire loop (ops are pure functions returning a 2-word struct).

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <benchmark/benchmark.h>

#include "bridge.hpp"
#include "corpus_load.hpp"
#include "correctness_gate.hpp"

using namespace bench;

namespace {

// Throughput dataset: independent canonical class-N operands, built once.
const BinaryDataset& dataset_N() {
    static const BinaryDataset d = make_binary_dataset(generate_binary(InputClass::N));
    return d;
}

// Latency dataset: near-unit operands so add/sub chains stay bounded (see the
// mul/div drift caveat in bid_inputs.hpp).
const BinaryDataset& dataset_lat() {
    static const BinaryDataset d = make_binary_dataset(generate_latency_binary());
    return d;
}

// Active magnitude profile (BenchmarkMatrix.md §2.1) for the per-band datasets,
// read ONCE from the SWEPT_PROFILE env var (default P-gen). P-fin/P-max clamp the
// operand widths in generate_profiled; main() restricts the run to each profile's
// feasible bands (the corpus every other port reads is dumped from these same
// generators, so the C bench sweeps byte-identical operands).
Profile swept_profile() {
    static const Profile p = [] {
        const char* s = std::getenv("SWEPT_PROFILE");
        if (!s || std::strcmp(s, "P-gen") == 0) return Profile::P_gen;
        if (std::strcmp(s, "P-fin") == 0) return Profile::P_fin;
        if (std::strcmp(s, "P-max") == 0) return Profile::P_max;
        std::fprintf(stderr, "unknown SWEPT_PROFILE '%s' (expect P-gen|P-fin|P-max)\n", s);
        std::exit(1);
    }();
    return p;
}

// The active profile's corpus directory name.
const char* swept_profile_name() {
    switch (swept_profile()) {
    case Profile::P_fin: return "P-fin";
    case Profile::P_max: return "P-max";
    default:             return "P-gen";
    }
}

// Per-input-class throughput dataset, built once per class. Used to measure an
// op across the alignment bands (SQ same-qExp / NQ near-no-round / OQ overlap
// +round / FQ far-swamped). See www/BenchmarkMatrix.md §3.1. Operand widths follow
// the active magnitude profile; FM (the financial add/sub MIX) is intrinsically a
// P-fin band, so it is always generated under P-fin regardless of the profile.
const BinaryDataset& dataset(InputClass cls) {
    switch (cls) {
    case InputClass::FM: { static const BinaryDataset d = make_binary_dataset(load_band_pairs("P-fin", "MIX")); return d; }
    case InputClass::CP: { static const BinaryDataset d = make_binary_dataset(load_band_pairs(swept_profile_name(), "CP")); return d; }
    case InputClass::WP: { static const BinaryDataset d = make_binary_dataset(load_band_pairs(swept_profile_name(), "WP")); return d; }
    case InputClass::XP: { static const BinaryDataset d = make_binary_dataset(load_band_pairs(swept_profile_name(), "XP")); return d; }
    case InputClass::CD: { static const BinaryDataset d = make_binary_dataset(load_band_pairs(swept_profile_name(), "CD")); return d; }
    case InputClass::WD: { static const BinaryDataset d = make_binary_dataset(load_band_pairs(swept_profile_name(), "WD")); return d; }
    case InputClass::XD: { static const BinaryDataset d = make_binary_dataset(load_band_pairs(swept_profile_name(), "XD")); return d; }
    case InputClass::ET: { static const BinaryDataset d = make_binary_dataset(load_band_pairs(swept_profile_name(), "ET")); return d; }
    case InputClass::PT: { static const BinaryDataset d = make_binary_dataset(load_band_pairs(swept_profile_name(), "PT")); return d; }
    default:             return dataset_N();
    }
}

// The sign relation of an add/sub dataset variant (AddSubSignSplitWorkOrder):
// Same -> the <band>_ss corpus file, Opposite -> <band>_os.
enum class SignSplit { Same, Opposite };

// Sign-split datasets for the add/sub alignment bands (AddSubSignSplitWorkOrder):
// per band, a same-sign (`_ss`) and an opposite-sign (`_os`) variant with
// magnitudes identical to each other (post-assignment over the same draw
// sequence; see generate_binary_split). Each variant runs on BOTH add and sub —
// add x ss / sub x os measure the add path, add x os / sub x ss the magnitude-
// subtract path, so every cell is single-path and the sign-dispatch branch is
// statically predicted. Memoized per (class, split) like dataset().
const BinaryDataset& dataset_split(InputClass cls, SignSplit sp) {
    const bool same = (sp == SignSplit::Same);
#define SPLIT_CASE(CLS)                                                          \
    case InputClass::CLS: {                                                      \
        if (same) { static const BinaryDataset d = make_binary_dataset(          \
            load_band_pairs(swept_profile_name(), #CLS "_ss")); return d; }      \
        else      { static const BinaryDataset d = make_binary_dataset(          \
            load_band_pairs(swept_profile_name(), #CLS "_os")); return d; }      \
    }
    switch (cls) {
    SPLIT_CASE(SQ)
    SPLIT_CASE(NQ)
    SPLIT_CASE(MQ)
    SPLIT_CASE(OQ)
    SPLIT_CASE(FQ)
    default: return dataset_N();
    }
#undef SPLIT_CASE
}

// FMA (self + lhs*rhs) dataset — 3-operand. d128 arrays (s,l,r) plus parallel
// peer-operand arrays: every conformant reference exposes a TRUE fused multiply-add
// (__bid128_fma, decQuadFMA, mpd_qfma — all one-rounding), so FMA is NOT d128-only.
// Built once per regime from the FMA corpus files: FN (near ⇒ Barrett), FF (far ⇒ fits-128).
struct FmaDataset {
    std::vector<D128> s, l, r;                     // decimal128-c operands (self, lhs, rhs)
    std::vector<BID_UINT128> bs, bl, br;           // libbid operands (BID)
    std::vector<decQuad> qs, ql, qr;               // decNumber operands (DPD)
    std::vector<mpd_t*> ms, ml, mr;                // mpdecimal operands (arbitrary precision)
};
FmaDataset make_fma_dataset(bool far) {
    std::vector<FmaTriple> t = load_band_triples(far ? "FF" : "FN");
    FmaDataset d;
    d.s.reserve(t.size());  d.l.reserve(t.size());  d.r.reserve(t.size());
    d.bs.reserve(t.size()); d.bl.reserve(t.size()); d.br.reserve(t.size());
    d.qs.reserve(t.size()); d.ql.reserve(t.size()); d.qr.reserve(t.size());
    d.ms.reserve(t.size()); d.ml.reserve(t.size()); d.mr.reserve(t.size());
    for (const auto& x : t) {
        d.s.push_back(to_d128(x.fself));      d.l.push_back(to_d128(x.lhs));      d.r.push_back(to_d128(x.rhs));
        d.bs.push_back(to_libbid(x.fself));   d.bl.push_back(to_libbid(x.lhs));   d.br.push_back(to_libbid(x.rhs));
        d.qs.push_back(to_decquad(x.fself));  d.ql.push_back(to_decquad(x.lhs));  d.qr.push_back(to_decquad(x.rhs));
        d.ms.push_back(to_mpd(x.fself));      d.ml.push_back(to_mpd(x.lhs));      d.mr.push_back(to_mpd(x.rhs));
    }
    return d;
}
const FmaDataset& fma_dataset(bool far) {
    if (far) { static const FmaDataset d = make_fma_dataset(true);  return d; }
    else     { static const FmaDataset d = make_fma_dataset(false); return d; }
}

} // namespace

// ---- binary-op benchmark template ------------------------------------------
//
// LIBBID_FN: __bid128_* ;  D128_FN: d128_*_ctx. Both rounding + flag bearing.
// DECQ_FN: decQuad* (DPD fixed-128) ; MPD_FN: mpd_q* (arbitrary precision).
#define BENCH_BINARY(TAG, LIBBID_FN, D128_FN, DECQ_FN, MPD_FN)                  \
    static void BM_libbid_##TAG##_thr(benchmark::State& st) {                   \
        const auto& d = dataset_N();                                           \
        _IDEC_flags fl = 0;                                                     \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i) {                        \
                BID_UINT128 r = LIBBID_FN(d.lx[i], d.ly[i],                     \
                                          LIBBID_RND_NEAREST_EVEN, &fl);        \
                benchmark::DoNotOptimize(r);                                    \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.size());             \
        benchmark::DoNotOptimize(fl);                                           \
    }                                                                           \
    static void BM_d128_##TAG##_thr(benchmark::State& st) {                     \
        const auto& d = dataset_N();                                           \
        Flags fl = flags_make();                                               \
        Context ctx = make_ctx(&fl);                                            \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i) {                        \
                D128 r = D128_FN(d.dx[i], d.dy[i], &ctx);                       \
                benchmark::DoNotOptimize(r);                                    \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.size());             \
        benchmark::DoNotOptimize(fl);                                           \
    }                                                                           \
    static void BM_decq_##TAG##_thr(benchmark::State& st) {                     \
        const auto& d = dataset_N();                                           \
        decContext* qc = bench::decquad_ctx();                                  \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i) {                        \
                decQuad r; DECQ_FN(&r, &d.qx[i], &d.qy[i], qc);                 \
                benchmark::DoNotOptimize(r);                                    \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.size());             \
    }                                                                           \
    static void BM_mpd_##TAG##_thr(benchmark::State& st) {                      \
        const auto& d = dataset_N();                                           \
        const mpd_context_t* mc = bench::mpd_ctx();                             \
        uint32_t status = 0;                                                    \
        mpd_t* r = mpd_qnew();                                                  \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i) {                        \
                MPD_FN(r, d.mx[i], d.my[i], mc, &status);                       \
                benchmark::DoNotOptimize(r->data);                             \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.size());             \
        benchmark::DoNotOptimize(status);                                       \
        mpd_del(r);                                                             \
    }                                                                           \
    static void BM_libbid_##TAG##_lat(benchmark::State& st) {                   \
        const auto& d = dataset_lat();                                         \
        _IDEC_flags fl = 0;                                                     \
        BID_UINT128 acc = d.lx[0];                                              \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i)                          \
                acc = LIBBID_FN(acc, d.ly[i], LIBBID_RND_NEAREST_EVEN, &fl);    \
        benchmark::DoNotOptimize(acc);                                          \
        benchmark::DoNotOptimize(fl);                                           \
    }                                                                           \
    static void BM_d128_##TAG##_lat(benchmark::State& st) {                     \
        const auto& d = dataset_lat();                                         \
        Flags fl = flags_make();                                               \
        Context ctx = make_ctx(&fl);                                            \
        D128 acc = d.dx[0];                                                     \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i)                          \
                acc = D128_FN(acc, d.dy[i], &ctx);                              \
        benchmark::DoNotOptimize(acc);                                          \
        benchmark::DoNotOptimize(fl);                                           \
    }                                                                           \
    static void BM_decq_##TAG##_lat(benchmark::State& st) {                     \
        const auto& d = dataset_lat();                                         \
        decContext* qc = bench::decquad_ctx();                                  \
        decQuad acc = d.qx[0];                                                  \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i)                          \
                DECQ_FN(&acc, &acc, &d.qy[i], qc);                              \
        benchmark::DoNotOptimize(acc);                                          \
    }                                                                           \
    static void BM_mpd_##TAG##_lat(benchmark::State& st) {                      \
        const auto& d = dataset_lat();                                         \
        const mpd_context_t* mc = bench::mpd_ctx();                             \
        uint32_t status = 0;                                                    \
        mpd_t* acc = mpd_qnew();                                                \
        mpd_qcopy(acc, d.mx[0], &status);                                       \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i)                          \
                MPD_FN(acc, acc, d.my[i], mc, &status);                         \
        benchmark::DoNotOptimize(acc->data);                                    \
        benchmark::DoNotOptimize(status);                                       \
        mpd_del(acc);                                                           \
    }                                                                           \
    BENCHMARK(BM_libbid_##TAG##_thr);                                           \
    BENCHMARK(BM_d128_##TAG##_thr);                                             \
    BENCHMARK(BM_decq_##TAG##_thr);                                             \
    BENCHMARK(BM_mpd_##TAG##_thr);                                              \
    BENCHMARK(BM_libbid_##TAG##_lat);                                           \
    BENCHMARK(BM_d128_##TAG##_lat);                                             \
    BENCHMARK(BM_decq_##TAG##_lat);                                             \
    BENCHMARK(BM_mpd_##TAG##_lat)

// Per-alignment THROUGHPUT pair for a binary op over one input class. Lets us
// measure add across the alignment bands (one add body; the class selects how
// much alignment work it does — SQ/NQ ride the in-body pack-direct fast path,
// OQ aligns+rounds, FQ crosses into the unaligned/swamped helpers).
#define BENCH_THR_CLASS(TAG, DS, LIBBID_FN, D128_FN, DECQ_FN, MPD_FN)           \
    static void BM_libbid_##TAG(benchmark::State& st) {                         \
        const auto& d = (DS);                                                  \
        _IDEC_flags fl = 0;                                                     \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i) {                        \
                BID_UINT128 r = LIBBID_FN(d.lx[i], d.ly[i],                     \
                                          LIBBID_RND_NEAREST_EVEN, &fl);        \
                benchmark::DoNotOptimize(r);                                    \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.size());            \
        benchmark::DoNotOptimize(fl);                                           \
    }                                                                           \
    static void BM_d128_##TAG(benchmark::State& st) {                           \
        const auto& d = (DS);                                                  \
        Flags fl = flags_make();                                               \
        Context ctx = make_ctx(&fl);                                            \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i) {                        \
                D128 r = D128_FN(d.dx[i], d.dy[i], &ctx);                       \
                benchmark::DoNotOptimize(r);                                    \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.size());            \
        benchmark::DoNotOptimize(fl);                                           \
    }                                                                           \
    static void BM_decq_##TAG(benchmark::State& st) {                           \
        const auto& d = (DS);                                                  \
        decContext* qc = bench::decquad_ctx();                                  \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i) {                        \
                decQuad r; DECQ_FN(&r, &d.qx[i], &d.qy[i], qc);                 \
                benchmark::DoNotOptimize(r);                                    \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.size());            \
    }                                                                           \
    static void BM_mpd_##TAG(benchmark::State& st) {                            \
        const auto& d = (DS);                                                  \
        const mpd_context_t* mc = bench::mpd_ctx();                             \
        uint32_t status = 0;                                                    \
        mpd_t* r = mpd_qnew();                                                  \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i) {                        \
                MPD_FN(r, d.mx[i], d.my[i], mc, &status);                       \
                benchmark::DoNotOptimize(r->data);                             \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.size());            \
        benchmark::DoNotOptimize(status);                                       \
        mpd_del(r);                                                             \
    }                                                                           \
    BENCHMARK(BM_libbid_##TAG);                                                 \
    BENCHMARK(BM_d128_##TAG);                                                   \
    BENCHMARK(BM_decq_##TAG);                                                   \
    BENCHMARK(BM_mpd_##TAG)

// ---- lower-rung (tte/rnd) C-native arms ------------------------------------
//
// The flag-FREE ladder rungs, to sit beside the flag-bearing ctx rows above:
//   _tte = TTE_FN(x,y)              default ties-to-even, no Context/Flags
//   _rnd = RND_FN(x,y,round)        rounding-direction-only, no Flags
// libbid has NO flag-free rung (its ops always take &flags), so these rows are
// d128-native only — compare them against the matching
// BM_d128_##TAG ctx row to read the flag-sink cost on each port. DATASET is a
// `dataset(...)`/`dataset_N()` expression.
#define BENCH_RUNGS_C(TAG, DATASET, TTE_FN, RND_FN)                             \
    static void BM_d128_##TAG##_tte(benchmark::State& st) {                     \
        const auto& d = (DATASET);                                             \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i) {                        \
                D128 r = TTE_FN(d.dx[i], d.dy[i]);                             \
                benchmark::DoNotOptimize(r);                                    \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.size());            \
    }                                                                           \
    static void BM_d128_##TAG##_rnd(benchmark::State& st) {                     \
        const auto& d = (DATASET);                                             \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.size(); ++i) {                        \
                D128 r = RND_FN(d.dx[i], d.dy[i], ROUND_TIES_TO_EVEN);         \
                benchmark::DoNotOptimize(r);                                    \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.size());            \
    }                                                                           \
    BENCHMARK(BM_d128_##TAG##_tte);                                            \
    BENCHMARK(BM_d128_##TAG##_rnd)

// Tier-1 worked examples.
// add: decomposed by alignment band (SQ same-qExp / NQ near-no-round / OQ
// overlap+round / FQ far-swamped) instead of the blended class-N throughput,
// which is skewed toward the far/unaligned path. (_lat below stays near-unit =
// aligned fast path.) Operand widths follow the active SWEPT_PROFILE (default
// P-gen ≈ digit-length 1..34); P-fin uses the MIX band and P-max pins 33..34.
// Every add/sub band is sign-split into _ss (same-sign) / _os (opposite-sign)
// dataset variants so each cell measures ONE path (AddSubSignSplitWorkOrder);
// see dataset_split() above. See www/BenchmarkMatrix.md §2.1/§3.1.
BENCH_THR_CLASS(add_SQ_ss, dataset_split(InputClass::SQ, SignSplit::Same), __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd);
BENCH_THR_CLASS(add_SQ_os, dataset_split(InputClass::SQ, SignSplit::Opposite), __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd);
BENCH_THR_CLASS(add_NQ_ss, dataset_split(InputClass::NQ, SignSplit::Same), __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd);
BENCH_THR_CLASS(add_NQ_os, dataset_split(InputClass::NQ, SignSplit::Opposite), __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd);
BENCH_THR_CLASS(add_MQ_ss, dataset_split(InputClass::MQ, SignSplit::Same), __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd);
BENCH_THR_CLASS(add_MQ_os, dataset_split(InputClass::MQ, SignSplit::Opposite), __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd);
BENCH_THR_CLASS(add_OQ_ss, dataset_split(InputClass::OQ, SignSplit::Same), __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd);
BENCH_THR_CLASS(add_OQ_os, dataset_split(InputClass::OQ, SignSplit::Opposite), __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd);
BENCH_THR_CLASS(add_FQ_ss, dataset_split(InputClass::FQ, SignSplit::Same), __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd);
BENCH_THR_CLASS(add_FQ_os, dataset_split(InputClass::FQ, SignSplit::Opposite), __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd);

// sub: same alignment split. d128 subtract is x + (-y), so sub x ss lands on the
// magnitude-subtract path and sub x os on the add path — the mirror of add's cells.
BENCH_THR_CLASS(sub_SQ_ss, dataset_split(InputClass::SQ, SignSplit::Same), __bid128_sub, d128_subtract_ctx, decQuadSubtract, mpd_qsub);
BENCH_THR_CLASS(sub_SQ_os, dataset_split(InputClass::SQ, SignSplit::Opposite), __bid128_sub, d128_subtract_ctx, decQuadSubtract, mpd_qsub);
BENCH_THR_CLASS(sub_NQ_ss, dataset_split(InputClass::NQ, SignSplit::Same), __bid128_sub, d128_subtract_ctx, decQuadSubtract, mpd_qsub);
BENCH_THR_CLASS(sub_NQ_os, dataset_split(InputClass::NQ, SignSplit::Opposite), __bid128_sub, d128_subtract_ctx, decQuadSubtract, mpd_qsub);
BENCH_THR_CLASS(sub_MQ_ss, dataset_split(InputClass::MQ, SignSplit::Same), __bid128_sub, d128_subtract_ctx, decQuadSubtract, mpd_qsub);
BENCH_THR_CLASS(sub_MQ_os, dataset_split(InputClass::MQ, SignSplit::Opposite), __bid128_sub, d128_subtract_ctx, decQuadSubtract, mpd_qsub);
BENCH_THR_CLASS(sub_OQ_ss, dataset_split(InputClass::OQ, SignSplit::Same), __bid128_sub, d128_subtract_ctx, decQuadSubtract, mpd_qsub);
BENCH_THR_CLASS(sub_OQ_os, dataset_split(InputClass::OQ, SignSplit::Opposite), __bid128_sub, d128_subtract_ctx, decQuadSubtract, mpd_qsub);
BENCH_THR_CLASS(sub_FQ_ss, dataset_split(InputClass::FQ, SignSplit::Same), __bid128_sub, d128_subtract_ctx, decQuadSubtract, mpd_qsub);
BENCH_THR_CLASS(sub_FQ_os, dataset_split(InputClass::FQ, SignSplit::Opposite), __bid128_sub, d128_subtract_ctx, decQuadSubtract, mpd_qsub);

// P-fin add/sub: the single realistic financial MIX band (InputClass::FM) replaces
// SQ/NQ/OQ/FQ under the 64-bit money profile. Always generated under P-fin; the
// per-profile filter in main() selects it only for the P-fin run.
BENCH_THR_CLASS(add_MIX, dataset(InputClass::FM), __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd);
BENCH_THR_CLASS(sub_MIX, dataset(InputClass::FM), __bid128_sub, d128_subtract_ctx, decQuadSubtract, mpd_qsub);

BENCH_BINARY(add, __bid128_add, d128_add_ctx, decQuadAdd, mpd_qadd); // class-N blend + lat
BENCH_BINARY(mul, __bid128_mul, d128_multiply_ctx, decQuadMultiply, mpd_qmul);
BENCH_BINARY(div, __bid128_div, d128_divide_ctx, decQuadDivide, mpd_qdiv);

// mul: split by product digitLen (CP ≤34 no-scale / WP 35-38 128-bit rmp10 /
// XP >38 256-bit rmp10). See www/BenchmarkMatrix.md §3.2.
BENCH_THR_CLASS(mul_CP, dataset(InputClass::CP), __bid128_mul, d128_multiply_ctx, decQuadMultiply, mpd_qmul);
BENCH_THR_CLASS(mul_WP, dataset(InputClass::WP), __bid128_mul, d128_multiply_ctx, decQuadMultiply, mpd_qmul);
BENCH_THR_CLASS(mul_XP, dataset(InputClass::XP), __bid128_mul, d128_multiply_ctx, decQuadMultiply, mpd_qmul);

// div: split by divisor digitLen (CD 1-4 128÷64 / WD 5-19 256÷64 / XD 20-34
// 256÷128 Möller–Granlund). Scaled dividend = 34 + digitLen(y). §3.3.
BENCH_THR_CLASS(div_CD, dataset(InputClass::CD), __bid128_div, d128_divide_ctx, decQuadDivide, mpd_qdiv);
BENCH_THR_CLASS(div_WD, dataset(InputClass::WD), __bid128_div, d128_divide_ctx, decQuadDivide, mpd_qdiv);
BENCH_THR_CLASS(div_XD, dataset(InputClass::XD), __bid128_div, d128_divide_ctx, decQuadDivide, mpd_qdiv);
// Value-driven divide paths (residue EXACT): ET = exact/terminating (CD-width divisor,
// isolates the trailing-zero strip vs CD); PT = power-of-ten divisor (CD kernel). §3.3.
BENCH_THR_CLASS(div_ET, dataset(InputClass::ET), __bid128_div, d128_divide_ctx, decQuadDivide, mpd_qdiv);
BENCH_THR_CLASS(div_PT, dataset(InputClass::PT), __bid128_div, d128_divide_ctx, decQuadDivide, mpd_qdiv);

// Lower rungs (tte/rnd) beside the ctx rows above: C-native, same datasets. The
// flag-sink-cost comparison the discussion is about — each rung's row sits next
// to its _ctx sibling.
BENCH_RUNGS_C(add_SQ_ss, dataset_split(InputClass::SQ, SignSplit::Same), d128_add_tte, d128_add_rnd);
BENCH_RUNGS_C(add_SQ_os, dataset_split(InputClass::SQ, SignSplit::Opposite), d128_add_tte, d128_add_rnd);
BENCH_RUNGS_C(add_NQ_ss, dataset_split(InputClass::NQ, SignSplit::Same), d128_add_tte, d128_add_rnd);
BENCH_RUNGS_C(add_NQ_os, dataset_split(InputClass::NQ, SignSplit::Opposite), d128_add_tte, d128_add_rnd);
BENCH_RUNGS_C(add_MQ_ss, dataset_split(InputClass::MQ, SignSplit::Same), d128_add_tte, d128_add_rnd);
BENCH_RUNGS_C(add_MQ_os, dataset_split(InputClass::MQ, SignSplit::Opposite), d128_add_tte, d128_add_rnd);
BENCH_RUNGS_C(add_OQ_ss, dataset_split(InputClass::OQ, SignSplit::Same), d128_add_tte, d128_add_rnd);
BENCH_RUNGS_C(add_OQ_os, dataset_split(InputClass::OQ, SignSplit::Opposite), d128_add_tte, d128_add_rnd);
BENCH_RUNGS_C(add_FQ_ss, dataset_split(InputClass::FQ, SignSplit::Same), d128_add_tte, d128_add_rnd);
BENCH_RUNGS_C(add_FQ_os, dataset_split(InputClass::FQ, SignSplit::Opposite), d128_add_tte, d128_add_rnd);
BENCH_RUNGS_C(sub_SQ_ss, dataset_split(InputClass::SQ, SignSplit::Same), d128_subtract_tte, d128_subtract_rnd);
BENCH_RUNGS_C(sub_SQ_os, dataset_split(InputClass::SQ, SignSplit::Opposite), d128_subtract_tte, d128_subtract_rnd);
BENCH_RUNGS_C(sub_NQ_ss, dataset_split(InputClass::NQ, SignSplit::Same), d128_subtract_tte, d128_subtract_rnd);
BENCH_RUNGS_C(sub_NQ_os, dataset_split(InputClass::NQ, SignSplit::Opposite), d128_subtract_tte, d128_subtract_rnd);
BENCH_RUNGS_C(sub_MQ_ss, dataset_split(InputClass::MQ, SignSplit::Same), d128_subtract_tte, d128_subtract_rnd);
BENCH_RUNGS_C(sub_MQ_os, dataset_split(InputClass::MQ, SignSplit::Opposite), d128_subtract_tte, d128_subtract_rnd);
BENCH_RUNGS_C(sub_OQ_ss, dataset_split(InputClass::OQ, SignSplit::Same), d128_subtract_tte, d128_subtract_rnd);
BENCH_RUNGS_C(sub_OQ_os, dataset_split(InputClass::OQ, SignSplit::Opposite), d128_subtract_tte, d128_subtract_rnd);
BENCH_RUNGS_C(sub_FQ_ss, dataset_split(InputClass::FQ, SignSplit::Same), d128_subtract_tte, d128_subtract_rnd);
BENCH_RUNGS_C(sub_FQ_os, dataset_split(InputClass::FQ, SignSplit::Opposite), d128_subtract_tte, d128_subtract_rnd);
BENCH_RUNGS_C(add_MIX, dataset(InputClass::FM), d128_add_tte, d128_add_rnd);
BENCH_RUNGS_C(sub_MIX, dataset(InputClass::FM), d128_subtract_tte, d128_subtract_rnd);
BENCH_RUNGS_C(mul,    dataset_N(),             d128_multiply_tte, d128_multiply_rnd);
BENCH_RUNGS_C(div,    dataset_N(),             d128_divide_tte, d128_divide_rnd);
// Per-band mul/div rungs: the ties-to-even entries have their own one-frame
// kernels (GoUbdKernelGapWorkOrder.md L1-L3), which the _ctx rows above never reach.
BENCH_RUNGS_C(mul_CP, dataset(InputClass::CP), d128_multiply_tte, d128_multiply_rnd);
BENCH_RUNGS_C(mul_WP, dataset(InputClass::WP), d128_multiply_tte, d128_multiply_rnd);
BENCH_RUNGS_C(mul_XP, dataset(InputClass::XP), d128_multiply_tte, d128_multiply_rnd);
BENCH_RUNGS_C(div_CD, dataset(InputClass::CD), d128_divide_tte, d128_divide_rnd);
BENCH_RUNGS_C(div_WD, dataset(InputClass::WD), d128_divide_tte, d128_divide_rnd);
BENCH_RUNGS_C(div_XD, dataset(InputClass::XD), d128_divide_tte, d128_divide_rnd);
BENCH_RUNGS_C(div_ET, dataset(InputClass::ET), d128_divide_tte, d128_divide_rnd);
BENCH_RUNGS_C(div_PT, dataset(InputClass::PT), d128_divide_tte, d128_divide_rnd);

// FMA (self + lhs*rhs) — swept over the 3-operand FN (near ⇒ Barrett) / FF (far ⇒
// fits-128) regimes. d128_fma_tte(x,y,a) = x*y + a, so pass (lhs, rhs, self). Every
// conformant reference has a native fused multiply-add (one rounding), so each
// regime carries a d128 (flag-free _tte rung) + libbid + decQuad + mpd arm.
//
// FAR ∈ {false,true} expands to the FN / FF benchmark pair for each impl.
#define BENCH_FMA(FAR, TAG)                                                     \
    static void BM_d128_fma_##TAG##_tte(benchmark::State& st) {                 \
        const auto& d = fma_dataset(FAR);                                      \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.s.size(); ++i) {                      \
                D128 rr = d128_fma_tte(d.l[i], d.r[i], d.s[i]);                 \
                benchmark::DoNotOptimize(rr);                                   \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.s.size());           \
    }                                                                           \
    static void BM_libbid_fma_##TAG(benchmark::State& st) {                    \
        const auto& d = fma_dataset(FAR);                                      \
        _IDEC_flags fl = 0;                                                     \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.s.size(); ++i) {                      \
                BID_UINT128 r = __bid128_fma(d.bl[i], d.br[i], d.bs[i],         \
                                             LIBBID_RND_NEAREST_EVEN, &fl);     \
                benchmark::DoNotOptimize(r);                                    \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.s.size());           \
        benchmark::DoNotOptimize(fl);                                           \
    }                                                                           \
    static void BM_decq_fma_##TAG(benchmark::State& st) {                      \
        const auto& d = fma_dataset(FAR);                                      \
        decContext* qc = bench::decquad_ctx();                                  \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.s.size(); ++i) {                      \
                decQuad r; decQuadFMA(&r, &d.ql[i], &d.qr[i], &d.qs[i], qc);    \
                benchmark::DoNotOptimize(r);                                    \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.s.size());           \
    }                                                                           \
    static void BM_mpd_fma_##TAG(benchmark::State& st) {                       \
        const auto& d = fma_dataset(FAR);                                      \
        const mpd_context_t* mc = bench::mpd_ctx();                             \
        uint32_t status = 0;                                                    \
        mpd_t* r = mpd_qnew();                                                  \
        for (auto _ : st)                                                       \
            for (std::size_t i = 0; i < d.s.size(); ++i) {                      \
                mpd_qfma(r, d.ml[i], d.mr[i], d.ms[i], mc, &status);           \
                benchmark::DoNotOptimize(r->data);                             \
            }                                                                   \
        st.SetItemsProcessed((int64_t)st.iterations() * d.s.size());           \
        benchmark::DoNotOptimize(status);                                       \
        mpd_del(r);                                                             \
    }                                                                           \
    BENCHMARK(BM_d128_fma_##TAG##_tte);                                         \
    BENCHMARK(BM_libbid_fma_##TAG);                                             \
    BENCHMARK(BM_decq_fma_##TAG);                                               \
    BENCHMARK(BM_mpd_fma_##TAG);

BENCH_FMA(false, FN)
BENCH_FMA(true,  FF)

// TODO: sqrt/exp (unary template), fma (ternary), compare (returns int/bool),
// Tier-2/Tier-3 rows, parametrize over input classes (SQ/NQ/OQ/FQ/...), add the
// representation-conversion micro-bench, and a pre-timing correctness gate that
// asserts bit-identical BID output from both libraries.

// Custom main: run the correctness gate FIRST; refuse to benchmark on mismatch
// (skip with BENCH_SKIP_GATE=1 for harness debugging only).
int main(int argc, char** argv) {
    // Restrict the run to the active profile's feasible bands (BenchmarkMatrix.md
    // §2.1) unless the user already passed a --benchmark_filter. Positive alternations
    // only (this Google Benchmark build uses POSIX ERE — no negative lookahead):
    //   P-gen: today's full band set + the class-N blend/latency/rungs, minus the
    //          P-fin-only MIX arm.
    //   P-fin: MIX (add/sub) + CP/WP (mul) + CD/WD/ET/PT (div).
    //   P-max: SQ/OQ/FQ (add/sub) + XP (mul) + XD (div).
    std::vector<char*> args(argv, argv + argc);
    bool hasFilter = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strncmp(argv[i], "--benchmark_filter", 18) == 0) { hasFilter = true; break; }
    }
    std::string filterArg;
    if (!hasFilter) {
        const char* pe = std::getenv("SWEPT_PROFILE");
        if (pe && std::strcmp(pe, "FMA") == 0) {
            // FMA is regime-based (d128-only FN/FF), not a magnitude profile.
            filterArg = "--benchmark_filter=_fma_(FN|FF)";
        } else {
            switch (swept_profile()) {
            case Profile::P_gen:
                filterArg = "--benchmark_filter=_(SQ|NQ|MQ|OQ|FQ|CP|WP|XP|CD|WD|XD|ET|PT)|_(add|mul|div)_(thr|lat|tte|rnd)";
                break;
            case Profile::P_fin:
                filterArg = "--benchmark_filter=_(MIX|CP|WP|CD|WD|ET|PT)";
                break;
            case Profile::P_max:
                filterArg = "--benchmark_filter=_(SQ|OQ|FQ|XP|XD)";
                break;
            }
        }
        args.push_back(const_cast<char*>(filterArg.c_str()));
    }

    // Default to a 15-repetition run reporting only the MEDIAN aggregate — the
    // cross-port estimator (robust to the one-sided right tail; a true single order
    // statistic at odd count), matching the other ports' 15-rep median. emit_c.py
    // reads the *_median rows. Honour an explicit --benchmark_repetitions /
    // --benchmark_report_aggregates_only if the caller already set one.
    bool hasReps = false, hasAggOnly = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strncmp(argv[i], "--benchmark_repetitions", 23) == 0) hasReps = true;
        if (std::strncmp(argv[i], "--benchmark_report_aggregates_only", 34) == 0) hasAggOnly = true;
    }
    std::string repsArg = "--benchmark_repetitions=15";
    std::string aggArg  = "--benchmark_report_aggregates_only=true";
    if (!hasReps)    args.push_back(const_cast<char*>(repsArg.c_str()));
    if (!hasAggOnly) args.push_back(const_cast<char*>(aggArg.c_str()));

    int nargc = static_cast<int>(args.size());
    char** nargv = args.data();

    benchmark::Initialize(&nargc, nargv);
    if (benchmark::ReportUnrecognizedArguments(nargc, nargv)) return 1;

    const char* skip = std::getenv("BENCH_SKIP_GATE");
    if (!(skip && std::strcmp(skip, "0") != 0)) {
        if (!run_correctness_gate()) {
            std::fprintf(stderr, "correctness gate FAILED -- refusing to report timings\n");
            return 1;
        }
    } else {
        std::fprintf(stderr, "WARNING: correctness gate SKIPPED (BENCH_SKIP_GATE set)\n");
    }

    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();
    return 0;
}

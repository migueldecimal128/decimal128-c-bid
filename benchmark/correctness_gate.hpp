// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_BENCH_CORRECTNESS_GATE_HPP
#define DECIMAL128C_BENCH_CORRECTNESS_GATE_HPP

// Pre-timing correctness gate: a fast-but-wrong kernel is meaningless, so before
// benchmarking we assert the two libraries agree on the SAME inputs. On
// canonical finite operands two conforming, correctly-rounded decimal128
// implementations must produce bit-identical BID. NaN results are compared
// payload-agnostically (Intel first-NaN-wins vs GDAS sNaN-prefers is a known,
// legitimate divergence — the rosetta harness normalizes it).

#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "bridge.hpp"

namespace bench {

using LibbidBin = BID_UINT128 (*)(BID_UINT128, BID_UINT128, _IDEC_round, _IDEC_flags*);
using D128Bin   = D128 (*)(D128, D128, Context*);

struct GateResult { long checked = 0; long mismatch = 0; };

inline GateResult gate_binary_class(const char* op, const char* cls,
                                    LibbidBin lf, D128Bin df,
                                    const std::vector<BinaryPair>& in) {
    GateResult g;
    _IDEC_flags lfl = 0;
    Flags dfl = flags_make();
    Context ctx = make_ctx(&dfl);
    int shown = 0;
    for (const auto& p : in) {
        BID_UINT128 lr = lf(to_libbid(p.first), to_libbid(p.second),
                            LIBBID_RND_NEAREST_EVEN, &lfl);
        D128 dr = df(to_d128(p.first), to_d128(p.second), &ctx);
        g.checked++;

        // NaN-payload-agnostic: both NaN => agree.
        if (d128_isNaN(bench::libbid_to_d128(lr)) && d128_isNaN(dr)) continue;

        if (!d128_bitwiseEQ(bench::libbid_to_d128(lr), dr)) {
            g.mismatch++;
            if (shown++ < 4) {
                std::printf("    [%s/%s] x=%016llx%016llx y=%016llx%016llx | "
                            "libbid=%016llx%016llx d128=%016llx%016llx\n",
                            op, cls,
                            (unsigned long long)p.first.hi,  (unsigned long long)p.first.lo,
                            (unsigned long long)p.second.hi, (unsigned long long)p.second.lo,
                            (unsigned long long)lr.w[1],     (unsigned long long)lr.w[0],
                            (unsigned long long)(uint64_t)d128_rawHi64(dr),
                            (unsigned long long)(uint64_t)d128_rawLo64(dr));
            }
        }
    }
    return g;
}

// Returns true iff every checked op/class agrees. Extend `ops` as the pairing
// table fills in (unary/ternary/compare need their own gate shapes).
inline bool run_correctness_gate(std::size_t per_class = 5000) {
    struct Op  { const char* name; LibbidBin lf; D128Bin df; };
    struct Cls { const char* name; InputClass c; };

    const Op ops[] = {
        {"add", &__bid128_add, &d128_add_ctx},
        {"mul", &__bid128_mul, &d128_multiply_ctx},
        {"div", &__bid128_div, &d128_divide_ctx},
    };
    const Cls classes[] = {
        {"N",  InputClass::N},  {"SQ", InputClass::SQ}, {"NQ", InputClass::NQ},
        {"OQ", InputClass::OQ}, {"FQ", InputClass::FQ},
        {"CP", InputClass::CP}, {"WP", InputClass::WP}, {"XP", InputClass::XP},
        {"CD", InputClass::CD}, {"WD", InputClass::WD}, {"XD", InputClass::XD},
        {"ET", InputClass::ET}, {"PT", InputClass::PT},
        {"CX", InputClass::CX}, {"DQ", InputClass::DQ}, {"DL", InputClass::DL},
        {"SV", InputClass::SV},
    };

    std::printf("== correctness gate: bit-identical BID, NaN-payload-agnostic "
                "(%zu/class) ==\n", per_class);
    long total = 0, totalMis = 0;
    for (const auto& op : ops) {
        long opChk = 0, opMis = 0;
        for (const auto& cl : classes) {
            auto in = generate_binary(cl.c, per_class);
            GateResult g = gate_binary_class(op.name, cl.name, op.lf, op.df, in);
            opChk += g.checked;
            opMis += g.mismatch;
        }
        std::printf("  %-3s: %7ld checked, %6ld mismatch%s\n",
                    op.name, opChk, opMis, opMis ? "   <-- FAIL" : "   ok");
        total += opChk;
        totalMis += opMis;
    }
    std::printf("== gate %s: %ld checked, %ld mismatch ==\n",
                totalMis ? "FAILED" : "PASSED", total, totalMis);
    bool ok = totalMis == 0;
    return ok;
}

} // namespace bench

#endif

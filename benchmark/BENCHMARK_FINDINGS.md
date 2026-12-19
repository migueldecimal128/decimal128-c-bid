# Benchmark findings: Intel libbid vs decimal128-c

Context and results captured so far, so a session on another machine inherits the
"why" behind the harness. **Primary: x86-2019 (Intel i9-9880H Coffee Lake, macOS,
base 2.3 GHz, no turbo/affinity pinning) — the headline arch. arm64 macOS
retained below as cross-arch comparison (the "portable C" baseline). Linux perf
controls (cycles/instructions, performance governor, `taskset` pinning) still
outstanding.**

For build/run mechanics and the fairness checklist, see `README.md` in this dir.

## What this compares

- **Intel libbid** — the BID decimal library shipped in GCC's libgcc. Source:
  Intel RDFP Math Library (`IntelRDFPMathLib20U4/LIBRARY`, public API
  `src/bid_functions.h`). Built in the by-value / explicit-rounding+flags config
  (`CALL_BY_REF=0 GLOBAL_RND=0 GLOBAL_FLAGS=0`); exported symbols are
  `__bid128_*` (bid_conf.h renames them). It is **pure portable C** — no
  `__int128`, no intrinsics, no asm; its 64x64->128 multiply is hand-split into
  four 32x32 products.
- **decimal128-c** — this repo. Uses `unsigned __int128` (`Tier0.h
  umulHi_64_64x64`) -> a single hardware `mulq` on x86-64, and can reach
  MULX/ADCX/ADOX in its U256 chains under `-march`.

## Methodology

- **BID bridge.** libbid's `BID_UINT128` *is* the BID encoding, and decimal128-c
  holds BID in memory too, so the two take the same words. One canonical BID input
  set is fanned into each library's native form ONCE, outside the timed loop
  (kernel-only framing); decQuad and mpdecimal get theirs through a decimal string.
- **Correctness gate (runs before timing, aborts on mismatch).** Asserts the two
  libraries produce **bit-identical BID** on the same inputs, NaN-payload-agnostic
  (Intel first-NaN-wins vs GDAS sNaN-prefers is a legitimate divergence). Result:
  **120,000 / 120,000 bit-identical** across add/mul/div x 8 input classes.
- **Input classes** (canonical, coeff < 10^34): N (random), SE (same exp),
  NE (near, |dexp| 2-4), FE (far), CX (cancellation), DQ (divide quotient len),
  DL (digit-length sweep), SV (special values). RT (Intel readtest corpus) is a
  stub. Generators are deterministic (splitmix64).
- **Pairing.** decimal128-c uses the `_ctx` variant — libbid always computes
  flags, so the flag-accumulating `_ctx` form is the honest match.

### Fairness rules (learned the hard way)

1. **`-O` parity.** libbid's stock build is `-O0` (makefile `_CFLAGS_OPT` empty).
   Always set it. Both libraries built `-O3` for the results below.
2. **`-O3` barely helps libbid** — rebuilding it `-O2`->`-O3` moved only far-add
   (+13%); everything else <=3%. It is opt-saturated at `-O2` (portable
   32-bit-split C). So an `-O` mismatch favors decimal128-c; equalize it.
3. **decimal128-c's `verify` is ON by default.** It is gated on `VERIFY_ENABLED`
   (Verify.h, default 1), **independent of NDEBUG** — a plain CMake Release does
   NOT disable it. Benchmark the fast path with `-DVERIFY_ENABLED=0` (pass via
   CMAKE_C_FLAGS + CMAKE_CXX_FLAGS). `demand` is always-on (intended). NOTE: a
   former `target_compile_definitions(core PRIVATE VERIFY_ENABLED=1)` could
   override that flag (last `-D` wins, generator-dependent); removed so the
   override no longer masks `-DVERIFY_ENABLED=0`.
   Measured verify cost (arm64, back-to-back OFF vs ON, both `-march=native`) is
   **alignment-dependent, not "cheap ops hardest"** — it tracks the number of
   internal verify sites on the path: add SE ~7%, NE ~11%, **FE ~27%**, mul ~15%,
   div ~15% (sub mirrors add; sub_SE in the noise). The far/unaligned add path
   pays the most.
4. **`-march=native` on the target** — on x86 this is what lets decimal128-c's
   `__int128` paths use MULX/ADX; libbid gains little. Apply to both.

## Results

Both libraries built `-O3 -march=native`, decimal128-c `VERIFY_ENABLED=0`.
Throughput in M items/sec; latency in microseconds per kernel call. Repetition
stddev <=0.5% (CV mostly <0.2%) on both runs. Add and sub split by alignment
regime (one add body; the class selects the path — SE/NE with |dexp|<=4 ride
the in-body fast path, FE crosses into the `addFnzFnzUnaligned*` helpers;
sub = x + (-y), same paths):

### x86-2019 (i9-9880H Coffee Lake, macOS, headline)

**Pre-fix baseline** (before the FE fast path + LTO; kept for the record — see the
post-fix table below and the "2026-06-22: FE add/sub fast path + LTO" section):

| op / class | libbid (M/s) | decimal128-c (M/s) | winner |
|---|---|---|---|
| add SE (same exp) | 19.6 | 59.8 | **d128 3.05x** |
| add NE (near)     | 16.3 | 39.1 | **d128 2.40x** |
| add FE (far)      | 19.6 | 11.8 | **libbid 1.66x** |
| sub SE (same exp) | 17.2 | 84.2 | **d128 4.89x** |
| sub NE (near)     | 14.7 | 32.7 | **d128 2.23x** |
| sub FE (far)      | 17.4 | 11.4 | **libbid 1.53x** |
| mul (class N)     | 8.3  | 14.1 | **d128 1.71x** |
| div (class N)     | 6.8  | 4.8  | **libbid 1.44x** |

Latency (microseconds per kernel call, lower is better):

| op  | libbid (us) | decimal128-c (us) | winner |
|---|---|---|---|
| add | 140.6 | 66.5  | **d128 2.12x** |
| mul | 102.2 | 62.2  | **d128 1.64x** |
| div | 625.4 | 560.7 | d128 1.12x (chain dynamics, see Outstanding) |

**Post-fix (2026-06-22, FE fast path + `-flto`, `VERIFY_ENABLED=0`, 10 reps,
within-run ratios).** All paired classes re-run; the FE deficit is gone and d128
now leads every add/sub/mul class. libbid's absolute times drift ~20% run-to-run
on this unpinned laptop (it is the same prebuilt `libbid.a`), so read the
same-process ratios, not the absolute M/s; libbid's alignment-flat ~16 M/s on
add SE *and* FE is the within-run stability check.

| op / class | libbid (M/s) | decimal128-c (M/s) | winner |
|---|---|---|---|
| add SE (same exp) | 16.0 | 32.8 | **d128 2.04x** |
| add NE (near)     | 13.6 | 28.9 | **d128 2.12x** |
| add FE (far)      | 16.1 | 17.4 | **d128 1.08x** |
| sub SE (same exp) | 13.9 | 40.3 | **d128 2.90x** |
| sub NE (near)     | 12.2 | 26.6 | **d128 2.18x** |
| sub FE (far)      | 14.0 | 16.7 | **d128 1.20x** |
| mul (thr)         | 7.5  | 16.4 | **d128 2.18x** |
| div (thr)         | 6.3  | 5.3  | **libbid 1.18x** |

Latency (microseconds per kernel call, lower is better):

| op  | libbid (us) | decimal128-c (us) | winner |
|---|---|---|---|
| add | 183.6 | 104.8 | **d128 1.75x** |
| mul | 132.3 | 87.2  | **d128 1.52x** |
| div | 653.1 | 486.6 | **d128 1.34x** |

**Div is the one split decision on x86: libbid wins div *throughput* (1.18x) but
d128 wins div *latency* (1.34x).** A genuine throughput/latency inversion — the
divide kernel's serial dependency chain is shorter on d128 (latency win) but its
back-to-back issue rate is lower (throughput loss). Every other class is a clean
d128 win on both axes. Matches the pre-fix div picture (libbid won div throughput
1.44x there too); the FE/LTO work did not touch the divide path.

### arm64 macOS (cross-arch comparison, secondary)

| op / class | libbid (M/s) | decimal128-c (M/s) | winner |
|---|---|---|---|
| add SE (same exp) | 107 | 194 | **d128 1.82x** |
| add NE (near)     | 99  | 125 | **d128 1.27x** |
| add FE (far)      | 101 | 49  | **libbid 2.04x** |
| sub SE (same exp) | 101 | 297 | **d128 2.94x** |
| sub NE (near)     | 81  | 111 | **d128 1.37x** |
| sub FE (far)      | 89  | 48  | **libbid 1.86x** |
| mul (class N)     | 33  | 46  | **d128 1.41x** |
| div (class N)     | 26  | 17  | **libbid 1.55x** |

(Run-to-run noise ~ a few %; no turbo/affinity pinning on either arch.)

### POW10 native-128 storage re-run (2026-06-19, arm64)

Re-ran the full suite after the per-port POW10 storage conversion (PrimitiveLayer.md
**D44**: C/Swift/Rust moved to native 128-bit; C = `unsigned __int128[128]`, commit
`96f08cb`). **The structural results above are unchanged** — d128 still wins SE/NE
add+sub and mul (throughput *and* latency), libbid still wins FE add/sub and div
throughput. Fresh arm64 medians (10 reps, `-O3 -march=native`, `VERIFY_ENABLED=0`),
consistent with the arm64 table above within run noise — throughput libbid -> d128:
add SE 111 -> 175 M/s, add NE 100 -> 113, add FE 99 -> 50, sub SE 111 -> 269,
mul 31.7 -> 44.1, div 25.9 -> 15.8; latency add 69.2 -> 26.3 us, mul 29.4 -> 19.5,
div 291.9 -> 139.9.

**The POW10 conversion itself was perf-neutral-to-better.** Before/after on the
pow10-heavy `mul` (flat-int64 vs native-u128, same machine, back-to-back) was within
noise — throughput 46.6 vs 46.5 M/s, latency 19.55 vs 19.54 us. And the `mulPow10`
Region-A table read DROPPED a load in the disasm: **3 (base + two 8-byte `ldr`) -> 2
(base + one 16-byte `ldp`** of the aligned u128 element), since native `unsigned
__int128` is 16-byte aligned. The dword-accessor surface (`pow10_128_dw0/_dw1`, etc.)
is unchanged, so this is a private storage-spelling change only — no algorithmic effect.

### The structural result (confirmed on both archs)

- **decimal128-c is alignment-SLOPED.** x86 add 59.8 -> 39.1 -> 11.8 M/s
  (SE->NE->FE), ~5.1x spread; sub even steeper at 7.4x (84.2 -> 32.7 -> 11.4).
  arm64 mirrors at ~3.9x / 6.2x. Fast when aligned, slow when far.
- **libbid is alignment-FLAT** (~17-20 M/s on x86, ~80-110 on arm64, regardless
  of exponent gap — constant-cost algorithm).
- **Crossover between NE and FE.** decimal128-c wins same/near; libbid wins far.
- decimal128-c's aligned *subtract* is its fastest op (x86: 84.2 M/s / 11.9 ns;
  arm64: 297 M/s / 3.4 ns) — the opposite-sign magnitude-subtract branch skips
  the >=10^34 / `finalize` check that like-sign addition can trigger.
- **mul** is a decimal128-c strength (its `__int128` multiply); **div** is a
  libbid strength. As predicted, `-march=native` on x86 widened the mul lead
  (1.41x arm64 -> 1.71x x86) and narrowed the div gap (1.55x -> 1.44x) via
  MULX/ADX.
- **Caution: blended class-N add HIDES the SE/NE wins.** On x86 the blended
  throughput is d128 11.6 vs libbid 12.8 (d128 slightly LOSES blended) because
  the unaligned class dominates. On arm64 the same blend is d128 49 vs libbid 91.
  Always decompose add/sub by alignment.

## 2026-06-22: FE add/sub fast path + LTO — the far gap closed

The far/unaligned add/subtract loss below has now been **addressed** in two
stacked changes (arm64, `-O3 -march=native`, `VERIFY_ENABLED=0`; libbid is the
invariant control, ratios are load-bearing):

**1. A specialized finalize entry + swamped-operand fast path (shipped, all five
ports).** Probe attribution localized ~47% of the FE cost to the finalize engine:
the general `finalize_128_ctx` is entered with a residue-bearing coefficient on a
path that can never reach its `RESIDUE_EXACT` fast exit, so it always runs the
full underflow-divert + digit-length scan. Fix: `finalizeAddSubFnz_128_ctx`, a
finalize entry under a *provable* contract (`qExp >= -6176`, `coeff < 10^35`) the
unaligned helpers satisfy, replacing the digit-length scan with one `10^34`
compare + at-most-one divide-by-10; plus a swamped-operand fast path that skips
the wide `divPow10` and the add when the smaller operand falls strictly below the
result's LSD (output identical to the divide path's `quot=0`). Correctly-rounded:
full Rosetta/dectest/fptest green, 0 mismatches, in every port. Back-to-back FE
result: **add 1.99x -> 1.58x behind, sub 1.96x -> 1.53x behind** (d128's share of
libbid throughput 50->64% / 51->65%); aligned SE/NE unchanged.

**2. LTO closes the rest (`-flto` wired into the Release build).** A gap-sweep
showed two things: (a) the bench's FE generator (exp gap 40-80) is ~95%
fully-swamped and samples the *cheap* tail — the real cost **peaks at moderate
gaps (20-34, ~45 M/s)** where partial-overlap divides dominate, which the bench
under-samples; (b) the dominant remaining cost is the **cross-TU call** into the
finalize/divPow10 engine (the core's hot `add -> divPow10 -> finalize` chain
spans translation units by design — the xplat code-size regime). Full `-flto`
recovers that inlining at link and flattens the moderate-gap peak ~1.4-1.6x.
Full harness, Release `-flto` end-to-end (libbid harness-inflated here, so read
the ratios): **add FE d128 1.09x AHEAD, sub FE d128 1.06x AHEAD** — d128 now wins
or ties every add/sub/mul class, div narrowed to 1.20x. The transparent
plain-link-consumer config (library LTO, consumer does not LTO-link) lands FE at
libbid ~1.18x ahead — most of the win with zero consumer effort; full parity
needs the consumer to also `-flto`-link (the cross-TU inlining is realized at the
final link; documented in the root `CMakeLists.txt`). LTO is Release-only with a
`-DDECIMAL128C_NO_LTO=ON` opt-out (it trades build time + code size).

**x86 (i9) re-run — done 2026-06-22.** Both changes confirmed on the headline
box (i9-9880H, `-O3 -march=native -flto`, `VERIFY_ENABLED=0`, Release; within-run
ratios — libbid is the invariant control but its *absolute* times drift ~20%
run-to-run on this unpinned laptop, so only same-process libbid-vs-d128 is
trustworthy). Fast-path + LTO end-to-end, FE medians (10 reps, two runs agree):
**add FE d128 1.09x AHEAD** (d128 ~234.7us vs libbid ~255.1us),
**sub FE d128 1.20x AHEAD** (d128 ~244.3us vs libbid ~292.8us). So x86 lands the
same add result as arm64 (1.09x) and a *wider* sub lead (1.20x vs arm64's 1.06x).
Gotcha worth recording: a **stale non-LTO `build-bench`** measured d128 at
1.53-1.66x *behind* (matching the pre-fix x86 deficit) — i.e. LTO alone is a
~1.48x swing on this path and flips d128 from behind to ahead; always confirm
`-flto` is on the actual compile/link lines, not just the source/CMakeLists.

## Optimization target

**UPDATE 2026-06-22 — addressed; see the section above.** The original analysis,
kept for the record:

**The far/unaligned add path (`addFnzFnzUnaligned*` in `core/src/D128ArithAddSub.c`)
is decimal128-c's one clear loss** — confirmed on both archs. On x86 it costs
1.53-1.66x vs libbid on FE add/sub (arm64: 1.86-2.04x); MULX/ADX shave the gap a
little but it's still the dominant deficit. SE/NE win 2.2-4.9x on x86, 1.3-2.9x
on arm64. Shared by add AND sub (sub routes through it via `x + (-y)`), so a
single fix helps both.

It is a **double hotspot**: the same far/unaligned path also carries the heaviest
`verify` overhead (~27% on arm64, vs ~7% on the aligned path — see Fairness rule
3). So it loses on both axes — algorithm shape and assert density — and is the
highest-leverage place to optimize.

## Outstanding work

- **x86 base run done on macOS (i9-9880H); both predicted shifts confirmed**
  (mul lead widened, div gap narrowed under MULX/ADX). Still need a Linux x86
  run with proper perf hygiene: `--benchmark_perf_counters=CYCLES,INSTRUCTIONS`,
  turbo off, `performance` governor, `taskset` pinning — for cycle-accurate
  numbers and to factor out macOS thermal/turbo noise (absolute throughput on
  the macOS x86 run is 3-5x lower than arm64 in both libs, almost certainly
  clock state rather than algorithmic; the ratios are what's load-bearing).
- **mul/div latency still drifts** (near-unit chain pulls acc toward 0/Inf — d128
  div_lat came out < its throughput on both archs). Needs reciprocal pairing or
  periodic reseed. add latency + all throughput are valid.
- Extend the gate + benchmarks to **unary (sqrt/exp), ternary (fma), and compare**
  shapes.
- Wire the **RT (Intel readtest) corpus loader** for a realistic mixed input set.
- Equalize / document the assert posture decision for the shipping config.

## Scope notes

- **Trig is permanently out of scope** for decimal128 — never add or flag it.
- `pow` / `npow` are wanted but not yet implemented.
- Narrowing/binary conversions and non-int64 integer conversions are out of scope.

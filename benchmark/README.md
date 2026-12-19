# libbid vs decimal128-c benchmark (skeleton)

Microbenchmark comparing **decimal128-c** against three reference decimal
libraries on identical BID inputs: Intel **libbid** (native BID), IBM/Cowlishaw
**decQuad** (DPD fixed-128), and Stefan Krah's **mpdecimal** (arbitrary
precision, pinned to an IEEE decimal128 context). See the cross-session design
notes in memory (`benchmark-libbid-vs-c.md`) for the full plan and op-pairing table.

> **Status: SKELETON.** Tier-1 `add`/`mul`/`div` are wired as worked examples
> across all four arms {libbid, d128, decq, mpd} × {throughput, latency}. Input
> generators implement `N`/`SE`/`NE`/`FE`/`SV`; the rest are stubbed. The
> correctness gate and most ops are TODO.

## Files
- `libbid_shim.h` — minimal `__bid128_*` prototypes in the chosen config (by
  value, explicit rounding + flags). No dependency on libbid's header tangle.
- `bid_inputs.{hpp,cpp}` — canonical BID input-class generators (deterministic).
- `bridge.hpp` — fan a canonical input set into each lib's native form, ONCE,
  outside the timed loop (kernel-only framing).
- `bench_main.cpp` — the Google Benchmark registrations.

## Build libbid first (matching config, optimized)
The stock libbid build is unoptimized (`-O0`); you **must** set opt flags, and
the config must match `libbid_shim.h`. Put the Intel lib at the **standard
location** `~/intel-libbid/IntelRDFPMathLib20U4/` (same path on every machine —
that's what the CMake default `LIBBID_DIR` expects), then build in place:
```sh
cd ~/intel-libbid/IntelRDFPMathLib20U4/LIBRARY
make CC=cc CALL_BY_REF=0 GLOBAL_RND=0 GLOBAL_FLAGS=0 \
     CFLAGS_OPT="-O3 -march=native"
# produces ./libbid.a (and ~246 .o files) right here in LIBRARY/
```
Build natively on each machine (`libbid.a` is per-arch — don't copy it across
arm64<->x86). The ~2019 x86 box gives the headline numbers; the arm64 Mac is a
secondary "portable C" point. Don't cross-compile.

## Fetch decNumber (the DPD peer, decQuad)
The second alternative is IBM/Cowlishaw **decNumber**'s `decQuad` (fixed-128, DPD).
CMake compiles it from source — fetch once into the default `DECNUMBER_DIR`
(`~/decnumber/decNumber`), or pass `-DDECNUMBER_DIR=/abs/path`:
```sh
mkdir -p ~/decnumber && cd ~/decnumber
curl -sLO http://speleotrove.com/decimal/decNumber-icu-368.zip
unzip -q decNumber-icu-368.zip       # creates ./decNumber/
```
No separate build step — the bench's CMake builds `decContext.c` + `decQuad.c`
(`-O3 -march=native -DDECLITEND=1`) into a `decquad` static lib and links it.

## Build mpdecimal (the arbitrary-precision peer, libmpdec)
The fourth arm is Stefan Krah's **mpdecimal** (`libmpdec`) — the library behind
CPython's `decimal`. Unlike the fixed-128 peers it is arbitrary-precision; the
bench pins it to an IEEE decimal128 context (`mpd_ieee_context(&c, 128)`) and
uses the quiet `mpd_q*` ops with a caller-owned status word. Build the **static**
archive at `-O3` (the stock build is `-O2`), then point CMake at its `libmpdec/`
dir (default `~/libmpdec/mpdecimal-4.0.1/libmpdec`, override `-DMPDECIMAL_DIR=`):
```sh
curl -sLO https://www.bytereef.org/software/mpdecimal/releases/mpdecimal-4.0.1.tar.gz
tar xzf mpdecimal-4.0.1.tar.gz && cd mpdecimal-4.0.1
./configure CFLAGS="-O3" && make        # produces libmpdec/libmpdec.a
```
CMake links `libmpdec.a` (the static archive — the tree also ships a `.dylib`
whose `install_name` is an uninstalled `/usr/local/lib`, so the bench forces the
`.a` to stay self-contained). Operands are fanned in once via the BID->string->
`mpd_qset_string` round trip, like decQuad; the `mpd_t` results live for the run.

## Build + run the benchmark
`LIBBID_DIR` defaults to `~/intel-libbid/IntelRDFPMathLib20U4/LIBRARY`; override
with `-DLIBBID_DIR=...` if the lib is elsewhere.
```sh
cd decimal128-c
cmake -B build-bench -DDECIMAL128C_BENCH=ON -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_FLAGS="-DVERIFY_ENABLED=0 -march=native" \
  -DCMAKE_CXX_FLAGS="-DVERIFY_ENABLED=0 -march=native"
cmake --build build-bench --target bench_libbid_vs_d128
./build-bench/bench/bench_libbid_vs_d128 --benchmark_repetitions=10 \
     --benchmark_report_aggregates_only=true
```
`-DVERIFY_ENABLED=0` measures decimal128-c's fast path (verify is on by default,
NDEBUG-independent); `-march=native` lets its `__int128` mul/div use MULX/ADX.
Apply identical flags to both libraries (libbid via `CFLAGS_OPT` above).

### LTO: use ThinLTO on recent AppleClang (full `-flto` is broken there)
d128's fast paths only reach the headline numbers when the cross-TU kernels are
inlined into the timed loop — that needs LTO. The project's default LTO path uses
**full** `-flto`, which is **miscompiled on Apple clang 21 / `ld-1267`** (Xcode-beta
toolchain): it emits worse-than-`-O0` code at link (kernels left un-inlined *and*
unoptimized — d128 add-SQ ~8.9 ns, slower than a no-LTO 5.4 ns). Use **ThinLTO**,
which inlines correctly and reproduces the recorded headline (add-SQ ~2.3 ns):
```sh
cmake -B build-bench -DDECIMAL128C_BENCH=ON -DCMAKE_BUILD_TYPE=Release \
  -DDECIMAL128C_NO_LTO=ON \
  -DCMAKE_C_FLAGS="-DVERIFY_ENABLED=0 -march=native -flto=thin" \
  -DCMAKE_CXX_FLAGS="-DVERIFY_ENABLED=0 -march=native -flto=thin" \
  -DCMAKE_EXE_LINKER_FLAGS="-flto=thin"
```
Equivalently `-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON` (CMake IPO = ThinLTO on
AppleClang). Verify the kernel actually inlined: `nm build-bench/bench/…` +
`otool -tV` should show **no** `bl _d128_add_ctx` inside `BM_d128_add_SQ`. On a
stable toolchain the default full-`-flto` path is fine.

## Fairness checklist (do NOT skip)
- **Same explicit opt flags for both** libraries. `-march`/BMI2/ADX help
  decimal128-c more than libbid (libbid is portable 32-bit-split C with no
  `__int128`); measure both at `-O2` and `-O2 -march=native` and report which.
- **decimal128-c assert posture must be the shipping one** (`verify`/`demand`):
  benchmark the configuration the library actually ships, or the numbers lie.
- **Correctness gate before trusting timing**: assert both produce bit-identical
  BID output on the input set (TODO in `bench_main.cpp`).
- On x86 **Linux** add `--benchmark_perf_counters=CYCLES,INSTRUCTIONS`, disable
  turbo, set the `performance` governor. (Unavailable on macOS arm64.)

## Known seam risk
`bridge.hpp` includes decimal128-c's C headers under `extern "C"` and needs
C++20 (designated initializers in inline headers). If a header won't compile as
C++, fall back to a thin **C** shim TU exposing non-inline `extern "C"` wrappers
— at the cost of a cross-TU call inside the timed loop (use LTO to recover
inlining, or accept it for the slower ops).

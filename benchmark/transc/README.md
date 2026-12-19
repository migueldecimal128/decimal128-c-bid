# transc_bench

Transcendental microbenchmark (`D48CWorkOrder.md` C-7): exp, exp10, ln, log10,
pow, pown n > 0, pown n < 0, ties-to-even, over the 64-input pools in
`resources/d48/bench_pool.txt`. Same pools and method as Swift
`Decimal128Transc` and zig `bench/transcendental.zig`: each rep cycles the
pool, ~30 ms per rep, minimum of 7.

Measure in a Release build with verify off and **ThinLTO** (full `-flto`, the
project's Release default, miscompiles on AppleClang 21):

    cmake -S . -B build-transc -DCMAKE_BUILD_TYPE=Release -DDECIMAL128C_NO_LTO=ON \
          -DCMAKE_C_FLAGS="-DVERIFY_ENABLED=0 -flto=thin" \
          -DCMAKE_EXE_LINKER_FLAGS="-flto=thin"
    cmake --build build-transc --target transc_bench
    ./build-transc/benchmark/transc/transc_bench

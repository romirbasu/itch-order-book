// Throughput of one producer and one consumer through the SPSC queue, with and without cache-line
// padding and with and without cached copies of the other side's index (see spsc_queue.hpp).
//
// Run it pinned to two physical cores, with the release preset:
//   Linux:    taskset -c 2,4 build/release/bench/bench_queue
//   Windows (cmd.exe): start /affinity 14 build\release\bench\bench_queue.exe  (hex mask 0x14 = CPUs 2,4)
#include <benchmark/benchmark.h>

#include <cstdint>
#include <memory>
#include <thread>

#include "queue/spsc_queue.hpp"

template <bool Padded, bool Cached>
static void BM_SpscThroughput(benchmark::State& state) {
    using Q = ob::SpscQueue<std::uint64_t, 4096, Padded, Cached>;
    auto q = std::make_unique<Q>();
    std::uint64_t v = 0;
    if (!q->try_push(1) || !q->try_pop(v)) {
        state.SkipWithError("SpscQueue isn't implemented yet (phase 4)");
        return;
    }

    const auto n = state.max_iterations;  // the loop below runs exactly this many times
    std::thread producer([&] {
        for (benchmark::IterationCount i = 0; i < n; ++i) {
            while (!q->try_push(static_cast<std::uint64_t>(i))) {
            }
        }
    });
    for (auto _ : state) {
        while (!q->try_pop(v)) {
        }
        benchmark::DoNotOptimize(v);
    }
    producer.join();
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK_TEMPLATE(BM_SpscThroughput, true, true)->Name("SpscThroughput/padded")->UseRealTime();
BENCHMARK_TEMPLATE(BM_SpscThroughput, false, true)->Name("SpscThroughput/unpadded")->UseRealTime();
BENCHMARK_TEMPLATE(BM_SpscThroughput, true, false)->Name("SpscThroughput/padded_nocache")->UseRealTime();
BENCHMARK_TEMPLATE(BM_SpscThroughput, false, false)->Name("SpscThroughput/unpadded_nocache")->UseRealTime();

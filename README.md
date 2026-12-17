# ITCH order book and matching engine

A C++23 project that parses real Nasdaq TotalView-ITCH 5.0 data, rebuilds every symbol's limit
order book, runs a price-time priority matching engine, and moves messages between threads
through a lock-free single-producer/single-consumer queue. Then it's benchmarked with latency
histograms and profiled for false sharing and cache misses.

**Status: scaffold.** Everything builds. The phase 0 tests pass. Every other phase's tests are
already written and fail until you implement that phase: the tests are the spec.
Look for `TODO(phase N)` in the code.

## Layout

```
src/
  common/    types, big-endian helpers, rdtsc + thread pinning
  itch/      message struct, length table, parser, memory-mapped file
  book/      Order, PriceLevel, OrderPool, OrderBook, BookBuilder (ITCH -> books)
  engine/    MatchingEngine (price-time priority)
  queue/     SpscQueue (lock-free ring buffer)
  stats/     LatencyHistogram
apps/
  itch_stats.cpp   phase 1: count message types, parse throughput
  replay.cpp       phases 4-5: parser thread -> queue -> book thread, latency histograms
tests/             GoogleTest, one executable per area, labelled by phase
bench/             Google Benchmark microbenchmarks
docs/              PLAN (phase checklist), DESIGN (interview walkthrough), RESULTS (numbers log)
data/              ITCH files go here (git-ignored)
```

## Build and test

The commands are the same on Windows (MinGW g++ + Ninja) and Linux. The first configure
downloads GoogleTest and Google Benchmark.

```powershell
cmake --preset debug
```

```powershell
cmake --build --preset debug
```

```powershell
ctest --preset debug -L phase1
```

Run one phase with `-L phaseN`, or everything with no `-L`. Phase 0 checks the scaffolding
itself and should always pass.

| Label  | Tests                                          | Done when                       |
|--------|------------------------------------------------|---------------------------------|
| phase0 | test_infra                                     | passes now                      |
| phase1 | test_parser                                    | parser decodes every book message |
| phase2 | test_order_book, test_book_builder             | book + ITCH rebuild correct     |
| phase3 | test_matching_engine, test_engine_differential | engine matches the naive oracle |
| phase4 | test_spsc_queue                                | queue correct, also under TSan  |
| phase5 | test_histogram                                 | percentiles within 1%           |

Other presets: `release` (-O3, for benchmark numbers), `profile` (RelWithDebInfo, for
perf/VTune), and `asan` / `tsan` (sanitizers, **Linux or macOS only**: MinGW has none).

## Running on real data

See [data/README.md](data/README.md) for where to download a sample day. Then:

```powershell
build/release/itch_stats data/01302019.NASDAQ_ITCH50
```

```powershell
build/release/replay data/01302019.NASDAQ_ITCH50 AAPL 2 4
```

## Tooling notes

- **Sanitizers** need Linux (or WSL2: `wsl --install`). Run the queue tests under `tsan`
  before trusting them, because x86 is strongly ordered and hides missing acquire/release.
- **Hardware counters** (`perf stat -e cache-misses`, `perf c2c`) are usually not available
  inside WSL2. Use Intel VTune (free, runs natively on Windows, has a false-sharing analysis)
  or AMD uProf, or a native Linux machine.
- MinGW's CMake can fail HTTPS downloads with "certificate signer not trusted". The build points
  it at `curl-ca-bundle.crt` next to the compiler automatically (see `cmake/Dependencies.cmake`).

# ITCH order book and matching engine

C++23. Parses Nasdaq TotalView-ITCH 5.0 market data, rebuilds every symbol's limit order book,
runs a price-time priority matching engine, and moves messages between threads through a
lock-free single-producer/single-consumer queue. Benchmarked with latency histograms and
optimised one measured change at a time.

## Results

On an i9-14900HX laptop, synthetic 20M-message ITCH workload, 500 symbols (details and method
in [docs/RESULTS.md](docs/RESULTS.md)):

| | Baseline | Optimised |
|---|---|---|
| Replay throughput (parse → queue → book) | 1.69 M msg/s | **4.57 M msg/s** (2.7×) |
| Matching engine, random flow | 90 ns/order | **43 ns/order** (2.1×) |
| Paced 500K msg/s, median latency | 807 ns | **321 ns** |
| Paced 500K msg/s, p99 latency | 238 ms | **< 0.1 ms** |
| SPSC queue across two cores, padded vs unpadded | | **3.5–4.8×** throughput |

What got it there: slab pools instead of new/delete (removed heap stalls from the tail), an
open-addressing order index instead of `std::unordered_map` (+86% throughput), and a flat sorted
price ladder instead of `std::map` (+25%). Design walkthrough: [docs/DESIGN.md](docs/DESIGN.md).

### On a real Nasdaq day

Replayed all **368 million messages** of Nasdaq's 30 January 2019 TotalView-ITCH file (11.25 GB,
8,695 symbols), with three independent checks ([docs/REAL_DAY.md](docs/REAL_DAY.md)):

- **The books close out exactly.** No message referenced an unknown order, no book was crossed
  or broke an invariant, and **0 orders were left after the close** (Nasdaq purges every order
  at end of day, so dropping or double-counting even one would show).
- **A second implementation agrees byte for byte.** An independent Python parser and book,
  written from the spec with no shared code, produced the identical file of top-5-level
  snapshots for 10 symbols at 368 points through the day (36,783 rows, same SHA-256).
- **Closing auctions match published closes to the cent** for all 8 Nasdaq-listed symbols
  checked (AAPL 165.25, MSFT 106.38, AMZN 1670.43, ...).

Speed on the real day: **32.5 M msg/s** parse-only, **5.2 M msg/s** parse + book on one thread,
and **359 ns median / 907 ns p90** end-to-end latency through the threaded pipeline paced at
1M msg/s. The real data also showed that one book thread is the bottleneck (the two-thread
pipeline is slower than one thread), and that this laptop's p99 is set by half-second machine
stalls that happen even with book updates switched off. Both are written up in
[docs/REAL_DAY.md](docs/REAL_DAY.md).

![Live orders across all Nasdaq books, 30 January 2019](docs/img/live_orders_20190130.svg)

About 173,000 resting orders (10% of the book) were pulled in the six minutes before the
14:00 FOMC statement, and took about 15 minutes to come back.

## Layout

```
src/
  common/    types, big-endian helpers, rdtsc + thread pinning
  itch/      message struct, spec length table, parser, memory-mapped file
  book/      Order, PriceLevel, SlabPool, OrderIndex, OrderBook, BookBuilder (ITCH -> books)
  engine/    MatchingEngine (price-time priority)
  queue/     SpscQueue (lock-free ring buffer)
  stats/     LatencyHistogram (log-linear, <1% error)
apps/        itch_stats (message counts, parse speed), replay (threaded pipeline + histograms),
             day_audit (full-day book health check and snapshots for cross-checking)
tools/       gen_itch (synthetic ITCH generator), reference_book.py (independent Python
             oracle), compare_snapshots.py, plot_activity.py
tests/       GoogleTest: 76 tests incl. randomised invariant checks and an engine-vs-oracle
             differential test
bench/       Google Benchmark microbenchmarks
scripts/     bench.ps1 (pinned, repeatable measurement), summarize.ps1
docs/        DESIGN (walkthrough), RESULTS (synthetic numbers), REAL_DAY (real Nasdaq day),
             PLAN (status, next steps)
results/     benchmark output (local, git-ignored), except real_day_20190130/: the
             committed evidence behind docs/REAL_DAY.md
```

## Build and test

Same commands on Windows (MinGW g++ + Ninja) and Linux. The first configure downloads
GoogleTest and Google Benchmark.

```powershell
cmake --preset debug
```

```powershell
cmake --build --preset debug
```

```powershell
ctest --preset debug
```

Presets: `debug`, `release` (-O3, for numbers), `profile` (RelWithDebInfo, for perf/VTune), and
`asan` / `tsan` (Linux/macOS only; they run in CI on every push).

## Reproduce the numbers

```powershell
cmake --preset release
```

```powershell
cmake --build --preset release
```

```powershell
build/release/gen_itch data/synthetic_20m.itch 20000000 500 1
```

```powershell
.\scripts\bench.ps1 -Label mine
```

```powershell
.\scripts\summarize.ps1 mine
```

On real data, see [data/README.md](data/README.md), then run
`build/release/replay <file> AAPL 2 4` (unpaced) or add a rate such as `500000` (paced).

## Notes

- **Sanitizers** need Linux or macOS; CI runs ASan/UBSan and TSan with Clang.
- **Hardware counters** (`perf stat`, `perf c2c`) usually aren't available in WSL2. Use Intel
  VTune or AMD uProf on Windows, or native Linux.
- MinGW's CMake can fail HTTPS downloads with "certificate signer not trusted". The build points
  it at the `curl-ca-bundle.crt` next to the compiler automatically.

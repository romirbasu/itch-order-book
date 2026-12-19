# Nasdaq ITCH order book & matching engine

[![ci](https://github.com/romirbasu/itch-order-book/actions/workflows/ci.yml/badge.svg)](https://github.com/romirbasu/itch-order-book/actions/workflows/ci.yml)
![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C)
![Nasdaq TotalView-ITCH 5.0](https://img.shields.io/badge/data-Nasdaq%20ITCH%205.0-0A66C2)
![sanitizers](https://img.shields.io/badge/CI-ASan%20%7C%20UBSan%20%7C%20TSan-555)

A C++23 market-data pipeline. It parses Nasdaq TotalView-ITCH 5.0, rebuilds the limit order book
for every listed stock, hands messages between threads through a lock-free queue, and includes a
price-time priority matching engine. It was optimised one measured change at a time, then run
on a **full real Nasdaq trading day** and checked against two independent sources.

| | |
|---|---|
| Real Nasdaq day replayed | **368,366,634 messages**, 11.25 GB, 8,695 order books (30 Jan 2019) |
| Book update latency, real day | **134 ns median, 623 ns p99** over 363M updates |
| Parsing | **32.5 M msg/s** |
| Parse + book, one core | **5.2 M msg/s**: the whole day in 71 s |
| Matching engine | **43 ns per order** (2.1× faster than the `std::map` baseline) |
| Correctness on the real day | books **byte-identical** to an independent implementation; closing auctions match published closes **to the cent** |

![Live orders across all Nasdaq books, 30 January 2019](docs/img/live_orders_20190130.svg)

*Every resting order on Nasdaq through one day. About 173,000 orders (10% of the book) were
pulled in the six minutes before the Fed's 14:00 FOMC statement and took 15 minutes to return.*

## How it works

```mermaid
flowchart LR
    F["&nbsp;&nbsp;ITCH file&nbsp;&nbsp;<br/>&nbsp;&nbsp;(mmap)&nbsp;&nbsp;"] -- "bounds-checked<br/>big-endian decode" --> P["&nbsp;&nbsp;Parser thread&nbsp;&nbsp;"]
    P -- "64-byte messages" --> Q[("&nbsp;&nbsp;SPSC ring&nbsp;&nbsp;<br/>&nbsp;&nbsp;lock-free&nbsp;&nbsp;")]
    Q --> B["&nbsp;&nbsp;Book thread&nbsp;&nbsp;"]
    B --> OB["&nbsp;&nbsp;8,695 order books&nbsp;&nbsp;"]
```

| Part | Design | Why |
|---|---|---|
| Orders ([order.hpp](src/book/order.hpp), [slab_pool.hpp](src/book/slab_pool.hpp)) | 48-byte `Order` from a slab pool; an intrusive FIFO list per price level | No heap allocation on the hot path; O(1) cancel with no search |
| Order lookup ([order_index.hpp](src/book/order_index.hpp)) | Open-addressing hash table: linear probing, Fibonacci hashing, backward-shift deletion, load ≤ 0.5 | One cache line per lookup instead of `std::unordered_map`'s node chasing; no tombstones as orders churn |
| Price levels ([order_book.hpp](src/book/order_book.hpp)) | Flat sorted array per side, searched from the best price | Activity clusters at the top of book, so most inserts and erases touch a few contiguous entries |
| Queue ([spsc_queue.hpp](src/queue/spsc_queue.hpp)) | Single-producer/single-consumer ring with release/acquire, padded indices, cached remote index | Padding gave 3.5–4.8× throughput across cores by removing false sharing |
| Parsing ([parser.cpp](src/itch/parser.cpp)) | Length-prefix framing, every field read with `memcpy` + byteswap | ITCH fields are unaligned and big-endian; a truncated file can't make it read past the buffer |
| Measurement ([histogram.hpp](src/stats/histogram.hpp), [replay.cpp](apps/replay.cpp)) | Log-linear histogram (<1% error); paced replay timed from each message's *scheduled* send time | Percentiles, not averages, without coordinated omission hiding stalls |

Full walkthrough: [docs/DESIGN.md](docs/DESIGN.md).

## Verified on a real Nasdaq day

Three independent checks on all 368M messages ([docs/REAL_DAY.md](docs/REAL_DAY.md), raw
outputs in [results/real_day_20190130/](results/real_day_20190130/)):

1. **The books close out exactly.** No message referenced an unknown order, no book crossed or
   broke an invariant, and **0 orders were left after the close**. Nasdaq purges every order at
   end of day, so dropping or double-counting even one order would show.
2. **A second implementation agrees byte for byte.** A separate Python parser and book, written
   from the spec with no shared code ([reference_book.py](tools/reference_book.py)), produced an
   identical file of top-5-level snapshots for 10 symbols at 368 points through the day (36,783
   rows, same SHA-256).
3. **Closing auctions match the published closes to the cent** for all 8 Nasdaq-listed symbols
   checked: AAPL 165.25, MSFT 106.38, AMZN 1670.43, GOOGL 1097.99, FB 150.42, TSLA 308.77,
   NVDA 137.39, QQQ 165.68.

## Optimised one measured change at a time

Each step was a separate commit, measured with the same pinned script
([docs/RESULTS.md](docs/RESULTS.md); synthetic 20M-message workload, 500 symbols):

| Step | Replay throughput | Matching engine | Paced p99 latency |
|---|---|---|---|
| Baseline: `std::map` levels, `std::unordered_map` index, `new`/`delete` | 1.69 M msg/s | 90 ns/order | 238 ms |
| + slab pool for orders | 1.97 M msg/s | 80 ns/order | 89 µs |
| + open-addressing order index | 3.66 M msg/s | 52 ns/order | 81 µs |
| + flat sorted price ladder | **4.57 M msg/s** (2.7×) | **43 ns/order** (2.1×) | 95 µs |

The slab pool fixed the tail (heap stalls had pushed p99 to 238 ms). The open-addressing index
gave the biggest throughput gain (+86%).

## What the real data showed

- **Two threads were slower than one.** Parsing runs at 32.5M msg/s, so the book thread is the
  whole bottleneck. Handing messages through a queue cost more than the parsing it took off that
  thread: 3.4M msg/s with two threads against 5.2M with one. The next step is several book
  threads sharded by stock, which needs no locking because each book is independent.
- **The pipeline's tail latency comes from the machine, not the code.** Paced at 1M msg/s it
  reaches 359 ns median and 907 ns p90, but p99 is set by half-second stalls on this laptop.
  Switching book updates off doesn't remove them. Credible tail numbers need Linux with
  isolated cores.

## Testing

- **76 GoogleTest tests**, including randomised invariant checks and a differential test of the
  matching engine against a naive reference engine.
- **CI on every push** ([workflow](.github/workflows/ci.yml)): GCC and Clang builds, plus
  AddressSanitizer + UndefinedBehaviorSanitizer and ThreadSanitizer for the lock-free queue.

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

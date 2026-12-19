# A real Nasdaq trading day

Everything in [RESULTS.md](RESULTS.md) was measured on synthetic data. This page replays a full
real day of Nasdaq TotalView-ITCH 5.0 through the same code and checks the result against two
independent sources. Raw outputs are in
[results/real_day_20190130/](../results/real_day_20190130/).

## The data

| | |
|---|---|
| File | `01302019.NASDAQ_ITCH50.gz` from Nasdaq's public sample directory (`emi.nasdaq.com/ITCH/Nasdaq ITCH/`) |
| Day | Wednesday 30 January 2019: Apple reported earnings the evening before, and the Fed's FOMC statement came out at 14:00 |
| Size | 4,764,426,091 bytes compressed (matches the server's listing), 11,245,883,092 bytes decompressed; gzip's CRC-32 and length check passed |
| Messages | **368,366,634**, of which 363,118,215 change a book |
| Books | 8,695 symbols with at least one order; peak of 1.74M live orders across all books |

Message mix (`itch_stats`):

| Type | Count | | Type | Count |
|---|---|---|---|---|
| A add | 162,970,455 | | U replace | 27,222,746 |
| D delete | 158,273,361 | | X partial cancel | 4,669,874 |
| E executed | 8,096,995 | | I NOII (auction imbalance) | 3,684,511 |
| F add with MPID | 1,725,898 | | P non-displayed trade | 1,326,184 |
| C executed at price | 158,886 | | Q cross (auction) | 17,430 |

## Correctness: three independent checks

### 1. The book's own accounting closes to zero

`day_audit` replays the whole day and checks every book at the end:

- **0 unknown order references.** Every execute, cancel, delete and replace in 368M messages
  pointed at an order the book was holding.
- **0 live orders at the end of the file.** Nasdaq removes every resting order after the
  close, so a book that dropped or double-counted even one order would end non-zero.
- **0 invariant failures and 0 crossed books** across all 8,695 symbols.
- Book updates (363,118,215) equal the sum of the A, F, E, C, X, D and U counts exactly.

### 2. A second implementation agrees exactly

[tools/reference_book.py](../tools/reference_book.py) is an independent oracle: a separate ITCH
parser written from the spec in Python, with the simplest possible book (dicts of price →
shares and order count). It shares no code with the C++.

Both implementations replay the full day and write the top 5 levels of each side for 10
symbols (AAPL, MSFT, AMZN, GOOGL, FB, TSLA, NVDA, SPY, QQQ, IWM) after every 1,000,000
messages: **368 snapshots, 36,783 rows** of price, shares and order count.

**The two files are byte-for-byte identical** (both SHA-256
`119811e56f01c34f14447fe28dc23c1d3e059e4ab554126a996422eb16845211`).
[tools/compare_snapshots.py](../tools/compare_snapshots.py) diffs them row by row. It was itself
checked by changing one share count in one row, which it caught.

### 3. Closing auction prices match the published closes

For Nasdaq-listed securities, the official closing price is the Nasdaq Closing Cross, printed in
ITCH as a `Q` message with cross type `C`. Compared with Yahoo Finance's as-traded
(not split-adjusted) closes for the same day:

| Symbol | Closing cross (ITCH) | Published close | |
|---|---|---|---|
| AAPL | 165.25 | 165.25 | match |
| MSFT | 106.38 | 106.38 | match |
| AMZN | 1670.43 | 1670.43 | match |
| GOOGL | 1097.99 | 1097.99 | match |
| FB | 150.42 | 150.42 | match |
| TSLA | 308.77 | 308.77 | match |
| NVDA | 137.39 | 137.39 | match |
| QQQ | 165.68 | 165.68 | match |
| SPY | 267.44 | 267.58 | not comparable: listed on NYSE Arca |
| IWM | 147.74 | 147.80 | not comparable: listed on NYSE Arca |

**8 of 8 Nasdaq-listed closes match to the cent.** SPY and IWM are listed on NYSE Arca, whose
own closing auction sets their official close; Nasdaq's cross for them was 500 and 200 shares.

The opening cross is not used as a check. It matched Yahoo's open for 6 of the 8; AAPL
(163.22 vs 163.25) and NVDA (134.80 vs 134.67) differ, because Yahoo's open is typically the
first consolidated trade across all venues rather than Nasdaq's opening auction price.

## What the day looks like

![Live orders across all Nasdaq books through 30 January 2019](img/live_orders_20190130.svg)

Resting orders across all 8,695 books, sampled every 1M messages (`activity.csv`). They build up
through the pre-market, sit at 1.5–1.7M during the session, and drop to zero after the close.

The dip at 14:00 is the Fed's FOMC statement. In the six minutes before it, about 173,000
resting orders (10% of the book) were pulled: 1,667,785 at 13:54 down to 1,494,337 at 14:00:16.
They took about 15 minutes to come back. The message rate jumped too: before 14:00 a million
messages took about 1.5 minutes, right after it they took about 10 seconds.

## Performance on real data

Same machine as RESULTS.md (i9-14900HX laptop, Windows 11, GCC 16.2, `-O3 -march=native`).

| Run | Real day | Synthetic (RESULTS.md) |
|---|---|---|
| Parse only (`itch_stats`) | **32.5 M msg/s** (11.3 s for 11.25 GB) | |
| Parse + book, one thread (`day_audit`) | **5.2 M msg/s** (71 s for the whole day) | |
| Parse thread → SPSC queue → book thread (`replay`, median of 3) | **3.4 M msg/s** (3.0–3.4) | 4.57 M msg/s |

What this showed that synthetic data didn't:

- **The two-thread pipeline is slower than one thread.** Parsing runs at 32.5M msg/s, so the
  book thread is the whole bottleneck. A second thread adds a queue hop, an envelope copy, two
  timestamps and two histogram updates per message, without relieving it. Each symbol's book is
  independent, so the fix is several book threads sharded by stock locate, with no locking
  (next step in [PLAN.md](PLAN.md)).
- **The book's cost is spread evenly, with no hot spot.** Timing every `apply()`
  (`day_audit ... profile`) shows the 15 most expensive symbols take only 6.7% of the time, at
  95–240 ns per message. QQQ and SPY lead because they have the most messages, not because they
  are expensive per message.
- **No stretch of the day is slow.** Every 1M-message chunk took 190–278 ms single-threaded,
  so even the busiest stretch (the close) runs at 3.6M msg/s.

### Book update latency

`day_audit ... profile` times every single `apply()` with `rdtsc`, pinned to one P-core at high
priority. Over the 363,118,215 messages that change a book (A, F, E, C, X, D, U):

| p50 | p90 | p99 | p99.9 | p99.99 | max |
|---|---|---|---|---|---|
| **134 ns** | 353 ns | **623 ns** | 1.5 µs | 37 µs | 6.5 ms |

This is the book's own cost per update, with no queue in the way, so the machine stalls that
dominate the pipeline's p99 (below) touch only a handful of samples here. The spread from
134 ns to 353 ns is cache behaviour: 8,695 books and 1.7M live orders don't fit in cache, so an
update that misses on the order index or its price level pays a trip to DRAM. The timer itself
adds about 10 ns. The single slowest update (6.5 ms, a delete on OLED) is far outside the
p99.99, which is consistent with the thread being interrupted rather than the book doing work.

### Pipeline latency


Paced replay sends message *i* at a fixed schedule and measures from the scheduled time, so
stalls are charged honestly (see RESULTS.md). At 1M msg/s, high priority, pinned to two
P-cores, with nothing else running:

| Paced 1M msg/s | p50 | p90 | p99 | p99.9 | max |
|---|---|---|---|---|---|
| Full pipeline (parse → queue → book) | **359 ns** | **907 ns** | 117 ms | 579 ms | 728 ms |
| Same, book updates switched off (`nobook`) | 217 ns | 250 ns | 1.1 ms | 451 ms | 584 ms |

The median and p90 are the real result. **The tail is not.** It comes from stalls of about half
a second, and the second row shows they happen even when the consumer does no book work at all.
The book can't explain them either: its slowest single update all day took 3.9 ms (a delete on
SAVE), and its slowest 1M-message chunk took 278 ms. They are the same 0.3–0.5 s machine stalls
seen on synthetic data (RESULTS.md). What the book does change is recovery: after a stall it
drains the backlog at about 4–5M msg/s, against tens of millions with book updates off. That is
why p99 is 117 ms with the book and 1.1 ms without. Credible tail numbers need Linux with
isolated cores.

An earlier run at normal priority, while other work ran on the same machine, had a p90 of
700 µs instead of 907 ns. Pinning a thread doesn't stop the OS putting other work on that core.

## Reproduce

```powershell
cmake --preset release
```

```powershell
cmake --build --preset release
```

```powershell
build/release/itch_stats data/01302019.NASDAQ_ITCH50
```

```powershell
build/release/day_audit data/01302019.NASDAQ_ITCH50 build/audit 1000000
```

```powershell
python tools/reference_book.py data/01302019.NASDAQ_ITCH50 build/audit/snapshots_py.csv --every 1000000
```

```powershell
python tools/compare_snapshots.py build/audit/snapshots_cpp.csv build/audit/snapshots_py.csv
```

`day_audit` takes about 70 s and the Python reference about 2.5 minutes on this machine.
Add `profile` after the symbol list to time every update by symbol.

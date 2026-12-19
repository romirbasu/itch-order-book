# Real day evidence: Nasdaq TotalView-ITCH 5.0, 30 January 2019

Raw outputs behind [docs/REAL_DAY.md](../../docs/REAL_DAY.md). The ITCH file itself (11.25 GB)
is not committed; see [data/README.md](../../data/README.md) to download it.

| File | What it is |
|---|---|
| `itch_stats.txt` | message counts by type and parse throughput |
| `day_audit.txt` | single-threaded replay: book health across all 8,695 books |
| `day_audit_profile.txt` | the same replay with every `apply()` timed (pinned, high priority): per-update latency histogram, cost by symbol, slowest message |
| `reference_py.txt` | the independent Python reference's own summary |
| `snapshots.csv` | top 5 levels per side for 10 symbols every 1M messages; C++ and Python produced this file byte-for-byte |
| `compare_snapshots.txt` | row-by-row diff of the two implementations |
| `closing_prices.csv` | ITCH opening/closing crosses vs published (Yahoo Finance, as-traded) open and close |
| `replay_unpaced_*.txt` | threaded pipeline, as fast as possible (throughput) |
| `replay_paced_1m.txt` | threaded pipeline paced at 1M msg/s, high priority, idle machine (latency) |
| `replay_paced_1m_nobook.txt` | the same with book updates switched off, to show the tail stalls come from the machine |
| `activity.csv` | live orders across all books, and time to process each 1M-message chunk (source of the chart) |

Prices in `snapshots.csv` are raw ITCH integers with 4 implied decimals (1652500 = $165.25).

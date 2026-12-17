# Results

All numbers measured on one machine with `scripts/bench.ps1` (release build, threads pinned to
two P-cores, high priority) and summarised with `scripts/summarize.ps1`.

**Machine:** Intel Core i9-14900HX laptop (8 P-cores + 16 E-cores, 32 threads), 32 GB RAM,
Windows 11, MinGW-w64 GCC 16.2, `-O3 -march=native`. Plugged in, Windows "Balanced" power plan.

**Workload:** `gen_itch` synthetic ITCH 5.0 file, 20,000,502 messages, 500 symbols with
Zipf-skewed activity, mix of ~45% add / 38% delete / 8% replace / 4% execute / 2% cancel /
3% other. This is synthetic, not a real Nasdaq day (see data/README.md to run on one).

Microbenchmarks: medians of 5 repetitions. Replay: median of 3 runs. "Paced" replays at a fixed
500,000 msg/s and measures each message's latency from its *scheduled* send time (avoiding
coordinated omission), parser thread → SPSC queue → book update.

## Order book: one change at a time

| Step | Change | Add+remove (ns) | Engine flow (ns/order) | Replay (M msg/s) | Paced p50 | Paced p99 |
|------|--------|-----------------|------------------------|------------------|-----------|-----------|
| 0 | baseline: `std::map` levels, `std::unordered_map` index, new/delete | 93.4 | 90.4 | 1.69 | 807 ns | 238 ms |
| 1 | slab pool for orders | 63.0 | 80.3 | 1.97 | 647 ns | 89 µs |
| 2 | open-addressing order index | 40.5 | 51.6 | 3.66 | 393 ns | 81 µs |
| 3 | flat sorted price ladder | 50.9 | 42.9 | 4.57 | 321 ns | 95 µs |

**Overall:** replay throughput 1.69 → 4.57 M msg/s (2.7×), engine 90 → 43 ns per order (2.1×),
paced median latency 807 → 321 ns (2.5×), paced p99 238 ms → under 0.1 ms.

What each step showed:

1. **Slab pool.** The big tail win. With new/delete, the paced run's p99 was 238 ms: occasional
   multi-millisecond stalls in the heap let a backlog build in the queue, and every message
   behind the stall paid for it. Taking allocation off the hot path removed the stalls.
2. **Open-addressing index.** The big throughput win (+86%). `std::unordered_map` allocates a
   node per insert and chases bucket → node pointers on every lookup. With ~800K live orders
   that's a cache miss or two per message; a flat array of 16-byte slots is usually one.
3. **Flat price ladder.** +25% replay throughput and −17% engine time, because real flow (and
   the synthetic flow) concentrates at the top of book, where the ladder's best-end scan touches
   a few contiguous entries. It made the add+remove microbenchmark *slower* (40.5 → 50.9 ns):
   that benchmark spreads orders uniformly over 100 levels, where a 100-node `std::map` stays in
   cache and the best-end scan rarely helps. Kept, because it wins on the realistic workloads.

**Not reported: p99.9.** Some paced runs, in both step 2 and step 3, hit a single 0.3–0.5 s
stall that dominates p99.9 and above, while other runs of the same binary stayed under 5 ms.
That points at OS interference on a non-isolated laptop (Balanced power plan, background
processes) rather than the code. Proper tail numbers need isolated cores on Linux (`isolcpus`,
performance governor).

## SPSC queue: false sharing and cached indices

`bench_queue`, one producer and one consumer moving 64-bit items. ns per item, medians from three
sets of 7–10 repetitions.

| Threads on | Padded + cached | Unpadded + cached | Padded, no cache | Unpadded, no cache |
|------------|-----------------|-------------------|------------------|--------------------|
| Two P-cores (CPUs 2, 4) | 5.8–6.8 | 20.9–28.3 | 4.4–8.3 | 3.8–29.9 |
| One P-core, two hyperthreads (CPUs 2, 3) | 4.1 | 4.3 | 12.2 | 17.0 |

- **Padding matters only across cores.** Putting producer and consumer state on separate cache
  lines gives 3.5–4.8× throughput between two physical cores. On hyperthreads of one core,
  which share an L1, the difference disappears (4.1 vs 4.3 ns): false sharing is a coherence
  cost between cores, and this shows it directly.
- **Cached indices buy predictability.** Without them, throughput varied by up to 8× between
  runs depending on whether the threads fell into lockstep. With them, results were stable.

## Not measured yet

- A real Nasdaq ITCH day (several GB). Run `itch_stats` and `replay` on one and add a row.
- Linux numbers with isolated cores; `perf stat` cache-miss counts per step (hardware
  counters aren't available to these tools on this Windows setup).

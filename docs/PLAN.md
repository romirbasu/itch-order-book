# Status and next steps

## Done
- [x] ITCH 5.0 parser with bounds checking; `itch_stats`
- [x] Order book, ITCH book builder, invariant checker
- [x] Price-time matching engine, differential-tested against a naive reference engine
- [x] Lock-free SPSC queue (release/acquire, padding, cached indices)
- [x] Latency histogram; `replay` with paced mode (no coordinated omission)
- [x] Optimisation pass, measured one change at a time (docs/RESULTS.md):
      slab pools, open-addressing order index, flat price ladder
- [x] Queue experiment: false sharing across cores vs hyperthreads, cached indices
- [x] Synthetic ITCH generator and repeatable benchmark scripts
- [x] GitHub Actions CI: GCC + Clang, ASan/UBSan and TSan presets (green on GitHub)
- [x] Real Nasdaq day (30 Jan 2019, 368M messages): zero unknown refs, zero orders left at
      end of day, books byte-identical to an independent Python reference at 368 snapshots,
      closing crosses match published closes (docs/REAL_DAY.md)

## Next
- [ ] Linux run with isolated cores; `perf stat` cache-miss counts per optimisation step
- [ ] Shard symbols across several book threads (on real data the single book thread is the
      bottleneck: two-thread replay is slower than one thread, see docs/REAL_DAY.md)
- [ ] Try 128-byte padding (adjacent-line prefetcher) and huge pages for the mapped file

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
- [x] GitHub Actions CI: GCC + Clang, ASan/UBSan and TSan presets (runs once pushed)

## Next
- [ ] Push to GitHub and confirm CI is green (sanitizers have only run in CI, not locally)
- [ ] Run on a real Nasdaq ITCH day; add the numbers to docs/RESULTS.md
- [ ] Cross-check top of book for a few symbols against an independent ITCH implementation
- [ ] Linux run with isolated cores; `perf stat` cache-miss counts per optimisation step
- [ ] Shard symbols across several book threads
- [ ] Try 128-byte padding (adjacent-line prefetcher) and huge pages for the mapped file

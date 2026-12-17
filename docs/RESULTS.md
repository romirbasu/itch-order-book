# Results log

One row per change, always measured the same way: `release` preset, threads pinned to the same
cores, the same ITCH file, at least 5 repetitions. Record the machine once at the top.

**Machine:** CPU model, cores, L1/L2/L3 sizes, OS, compiler version, governor/turbo settings.

## Microbenchmarks (bench_book, bench_queue)

| # | Change | BookAddRemove/100k (ns) | EngineRandomFlow (ns) | Queue padded (M/s) | Queue unpadded (M/s) | Evidence (profile, counters) |
|---|--------|------------------------|-----------------------|--------------------|----------------------|------------------------------|
| 0 | baseline (std::map, unordered_map, new/delete) | | | | | |

## End to end (replay, full sample day)

| # | Change | msgs/s | engine p50 | p99 | p99.9 | max | notes |
|---|--------|--------|------------|-----|-------|-----|-------|
| 0 | baseline | | | | | | |

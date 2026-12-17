# Plan

Each phase ends with its tests green. Don't start optimising before phase 6. A baseline that
is correct and simple is what makes the phase 6 before/after numbers mean something.

## Phase 1: parser (about 1 week)
- [ ] `itch::decode` and `Parser::next` in `src/itch/parser.cpp`
- [ ] `ctest -L phase1` green
- [ ] `itch_stats` on a real sample day: counts per type, throughput, ends exactly at the file
      size (no "stopped at byte" warning)
- [ ] Exercise: implement `MappedFile`'s move constructor and move assignment (rule of five)

## Phase 2: book reconstruction (1 to 2 weeks)
- [ ] `PriceLevel`, `OrderPool` (new/delete is fine for now), `OrderBook`, `BookBuilder::apply`
- [ ] `ctest -L phase2` green
- [ ] Debug run over a full day calling `check_invariants()` every N messages for a few symbols
- [ ] Differential check: top of book for 2 or 3 symbols at fixed times, compared against an
      established open-source ITCH implementation

## Phase 3: matching engine (about 1 week)
- [ ] `tests/reference_engine.hpp` first. Writing the oracle forces you to pin down the rules.
- [ ] `MatchingEngine` in `src/engine/matching_engine.cpp`
- [ ] `ctest -L phase3` green, including the differential test
- [ ] Bump the differential test to millions of operations once locally; keep CI fast

## Phase 4: SPSC queue (about 1 week)
- [ ] `try_push` / `try_pop` in `src/queue/spsc_queue.hpp`
- [ ] `ctest -L phase4` green, then green again under the `tsan` preset on Linux
- [ ] Write the memory-ordering argument in docs/DESIGN.md *before* looking anything up
- [ ] `replay` works end to end

## Phase 5: measurement (about 1 week)
- [ ] `LatencyHistogram` (`ctest -L phase5`)
- [ ] Paced mode in `replay`, so the queue isn't permanently full (see the comment at the top)
- [ ] Separate numbers for: engine cost per message, queue hop, end to end
- [ ] First row of docs/RESULTS.md: the baseline

## Phase 6: profile and fix (about 2 weeks)
For each change: hypothesis, profile evidence, change, before/after numbers, one row in RESULTS.
- [ ] False sharing in the queue (`bench_queue` padded vs unpadded, `perf c2c` or VTune).
      Note: the cached head/tail copies already remove most cross-core traffic, so the gap may
      be small. To see false sharing clearly, also try a variant without the cached copies,
      and run with the two threads pinned to different physical cores.
- [ ] Price levels: replace `std::map` with a flat structure (array indexed by price offset,
      or a sorted vector)
- [ ] Order index: replace `std::unordered_map` with open addressing or a flat array
- [ ] `OrderPool` as a slab plus free list; prove zero allocations on the hot path
- [ ] `Order` layout: hot fields first, one cache line
- [ ] Optional: huge pages / `MAP_POPULATE` for the mapped file

## Phase 7: write-up
- [ ] docs/DESIGN.md complete: you can walk through it in 10 minutes without notes
- [ ] README results section with the histograms

# Design

A ten-minute walkthrough, in the order an interviewer usually asks.

## 1. Two components, one book

ITCH is Nasdaq's *output* feed: matching has already happened inside the exchange. Every Add
Order rests, and fills arrive afterwards as Order Executed (`E`, or `C` at a different price).
So there are two separate things built on one `OrderBook`:

- **BookBuilder** rebuilds every symbol's book from ITCH. It never matches.
- **MatchingEngine** takes new/cancel/modify orders and *produces* trades with price-time
  priority. It's driven by synthetic flow (benchmarks, differential test), not by ITCH.

Replaying ITCH adds into the engine would test nothing: they never cross, because Nasdaq already
matched anything that would have.

## 2. Data flow and threads

```
mmap'd file ──► Parser (thread 1) ──► SpscQueue<Envelope> ──► BookBuilder (thread 2)
```

- The file is memory-mapped (`MappedFile`), so the OS pages it in on demand; nothing is copied.
- `Parser` frames messages with the 2-byte length prefix and decodes them into a flat, trivially
  copyable 56-byte `Msg` (type tag + every field the book needs). `Envelope` adds an 8-byte
  timestamp: exactly 64 bytes, one cache line per queue slot.
- Decoding uses `memcpy` + `std::byteswap`, never `reinterpret_cast` to a packed struct: ITCH
  fields are unaligned (UB through a typed pointer) and big-endian.
- Every message is bounds-checked against its length prefix and the spec length, so a truncated
  file or corrupt message can't make the parser read past the buffer.
- Two threads because parsing and book updates then overlap, and the queue is the only point
  of contact. If the consumer falls behind, the queue fills and the producer spins: back-pressure,
  never unbounded memory.
- What the real day showed: overlap only pays when both stages cost something. Parsing runs
  at 32.5M msg/s and the book at ~5M, so on the real Nasdaq day the two-thread replay
  (3.4M msg/s) is slower than one thread doing both (5.2M): the queue hop and per-message
  timestamps cost more than the parsing they take off the book thread. The fix is several book
  threads, sharded by stock locate (docs/REAL_DAY.md).

## 3. Ownership

| Object | Owned by | Others hold |
|--------|----------|-------------|
| `Order` | `OrderPool` (slab) | raw non-owning `Order*` (index, level list) |
| `PriceLevel` | the book's own `SlabPool<PriceLevel>` | `PriceLevel*` (ladder, `Order::level`) |
| `OrderBook` | `BookBuilder` via `unique_ptr`, indexed by stock locate; or `MatchingEngine` by value | `const OrderBook*` |
| mapped bytes | `MappedFile` (RAII, move-only) | `std::span<const std::byte>` |

- `BookBuilder` and `MatchingEngine` declare the pool *before* the books. Members are destroyed
  in reverse order, so books return their orders while the pool still exists. Swap them and the
  book destructors write into freed memory.
- `MappedFile` is move-only (rule of five): one owner of the mapping, and a moved-from object is
  empty and safe to destroy.
- Move semantics are deliberately *not* on the hot path: messages are 56-byte trivially copyable
  structs, and copying them is the cheapest thing you can do.

## 4. Order book structure

- **Orders at one price:** intrusive doubly linked list (`prev`/`next` inside `Order`), FIFO for
  time priority. Cancel from anywhere is O(1) and there's no separate node allocation.
  `Order::level` points back at the level, so execute/cancel never search for it.
- **Order lookup by id:** `OrderIndex`, open addressing with linear probing. Flat array of
  16-byte `{id, Order*}` slots, four per cache line. ITCH ids are nearly sequential, so they're
  spread with Fibonacci hashing (`id * 0x9E37...` >> shift). Deletion uses backward shift instead
  of tombstones, so probe chains don't degrade over a long day. Max load 0.5.
- **Price levels:** per side, a `std::vector<{key, PriceLevel*}>` sorted with the best price at
  the *back* (asks use `~price` as the key so one code path serves both sides). Search scans
  the last 8 entries, then binary searches. Most activity is at the top, so inserts and erases
  there move a few elements.
- **Memory:** orders and levels come from slab pools: chunks that never move, a LIFO free stack
  (recently freed memory is still in cache), no heap calls after warm-up.
- **Replace (`U`)**: remove the old id, add the new id on the same side at the back of its level.
  It loses time priority, as on the real exchange.
- **Correctness:** `check_invariants()` verifies sorting, level totals, list links,
  back-pointers, the index and leak counts. Tests call it after every random operation batch.

## 5. The SPSC queue and memory ordering

- Ring buffer of N (power of two) slots; `head_` and `tail_` only ever increase; slot =
  counter & (N−1). Empty when equal, full when `tail − head == N`.
- **Publishing:** the producer writes the slot, then `tail_.store(t+1, release)`. The consumer's
  `tail_.load(acquire)` that sees `t+1` *synchronises-with* that store, so the slot write
  happens-before the consumer's read. The same pairing on `head_` stops the producer overwriting
  a slot that's still being read.
- **Own counter loaded relaxed:** only this thread ever writes it, so there's no other thread's
  write to synchronise with.
- **Cached copies:** each side keeps a plain copy of the other's counter and only reloads the
  atomic when the copy says full/empty, so most operations touch no shared cache line.
- **Padding:** consumer data and producer data sit on separate 64-byte lines.
- **Why tests aren't enough:** x86 is strongly ordered, so dropping `release`/`acquire` usually
  still passes a stress test there. ThreadSanitizer (CI) checks against the C++ memory model
  rather than the hardware, and ARM would actually break.

Measured (docs/RESULTS.md): padding is 3.5–4.8× faster across two physical cores and makes no
difference on two hyperthreads of one core, which share an L1. That's direct evidence that the
cost is cross-core coherence traffic.

## 6. Measurement

- **rdtsc** for timestamps: about 20 cycles versus tens of ns for `steady_clock`; invariant TSC
  is synchronised across cores. Tiny cross-core disagreements are clamped to 0, not allowed to
  wrap around.
- **Histogram:** HdrHistogram-style log-linear buckets, 128 per power of two, so <1% relative
  error, fixed memory, O(1) record with no allocation.
- **Percentiles, not averages:** the mean hides exactly the stalls you care about.
- **Coordinated omission:** unpaced replay measures throughput only, because the queue sits full
  and "latency" is just backlog. Paced replay schedules message i at t0 + i/rate and measures from
  the schedule. A stall then charges every message it delayed, instead of the producer quietly
  sending fewer messages during the stall.
- **Method:** change one thing, rerun the same script on the same pinned cores, take medians.
  Laptop noise is real: some runs had 0.3–0.5 s OS stalls, so p99.9 isn't claimed.

## 7. What I'd do next

(Done since: a full real Nasdaq day, validated against an independent implementation and
published closing prices. See docs/REAL_DAY.md.)

- Linux with isolated cores, plus `perf stat` / `perf c2c` cache-miss counts per change.
- One book thread per group of symbols (shard by stock locate) to scale past one core. The
  real day says this is the next bottleneck to remove.
- Kernel-bypass input (a pcap of the multicast feed through a userspace NIC stack) instead of a
  file.

# Design

This is the interview walkthrough. Fill in each section in your own words as you build;
the prompts are the questions you should expect.

## 1. Two components, one book

ITCH is Nasdaq's *output* feed: matching has already happened. Every add rests, and fills
arrive as Order Executed (`E` / `C`) messages. So:

- **BookBuilder** rebuilds books from ITCH. No matching.
- **MatchingEngine** accepts new/cancel/modify orders and produces trades, using the same
  `OrderBook` structure. It's driven by synthetic flow (bench, differential test), not ITCH.

> Prompt: why can't you test the matching engine by replaying ITCH adds into it?

## 2. Data flow and threads

```
mmap'd file -> Parser (thread 1) -> SpscQueue<Envelope> -> BookBuilder (thread 2)
```

> Prompts: why one queue and two threads, not one thread? What's in `Envelope` and why is it
> trivially copyable and 64 bytes? What happens when the consumer falls behind?

## 3. Ownership

| Object       | Owned by                 | Others hold                  |
|--------------|--------------------------|------------------------------|
| Order        | OrderPool                | raw non-owning `Order*`      |
| OrderBook    | BookBuilder (`unique_ptr`) or MatchingEngine (by value) | `const OrderBook*` |
| Mapped bytes | MappedFile (RAII)        | `std::span<const std::byte>` |

> Prompts: why are members declared pool-first? What breaks if you swap them? Where do move
> semantics matter here, and why aren't they on the hot path?

## 4. Order book structure

> Prompts: why an intrusive list per level? Why the `Order::level` back-pointer? What did the
> `std::map` baseline cost and what replaced it (phase 6)? How do you handle `U` (replace)?

## 5. The SPSC queue and memory ordering

> Write the argument *before* reading about it: which store publishes the element, which load
> pairs with it, why your own index can be loaded relaxed, what the cached copies buy, and why
> a missing `release` can pass every test on x86 and still be a bug.

## 6. Measurement

> Prompts: why rdtsc? Why percentiles, not averages? What is coordinated omission and how
> does `replay` avoid (or not avoid) it? What is the queue hop measuring when the queue is full?

## 7. What I'd do next

> Prompts: multiple symbols per engine, sharding by symbol across cores, kernel-bypass input,
> persistence/recovery.

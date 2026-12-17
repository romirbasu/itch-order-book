// Single-threaded cost per operation of the order book and the matching engine on synthetic
// flow. Run before and after every phase 6 change, and log the numbers in docs/RESULTS.md.
//   build/release/bench/bench_book --benchmark_repetitions=5 --benchmark_report_aggregates_only
#include <benchmark/benchmark.h>

#include <random>
#include <vector>

#include "book/order_book.hpp"
#include "engine/matching_engine.hpp"

namespace {

constexpr std::size_t kMask = (1u << 16) - 1;

// Keep `depth` orders resting; each iteration adds one and removes the oldest.
// Prices are pre-generated so the RNG isn't part of what's measured.
void BM_BookAddRemove(benchmark::State& state) {
    ob::OrderPool pool(1u << 20);
    ob::OrderBook book(pool);
    if (!book.add(1, ob::Side::Buy, 100, 1) || !book.remove(1)) {
        state.SkipWithError("OrderBook isn't implemented yet (phase 2)");
        return;
    }

    std::mt19937_64 rng(42);
    std::vector<ob::Price> prices(kMask + 1);
    for (std::size_t i = 0; i < prices.size(); ++i) {
        // Even ids buy below 10'000, odd ids sell at or above it: the book never crosses.
        prices[i] = static_cast<ob::Price>(i % 2 == 0 ? 9'900 + rng() % 100 : 10'000 + rng() % 100);
    }
    const auto side = [](ob::OrderId id) { return id % 2 == 0 ? ob::Side::Buy : ob::Side::Sell; };

    const auto depth = static_cast<ob::OrderId>(state.range(0));
    ob::OrderId next = 2, oldest = 2;
    for (ob::OrderId i = 0; i < depth; ++i, ++next) book.add(next, side(next), prices[next & kMask], 100);

    for (auto _ : state) {
        book.add(next, side(next), prices[next & kMask], 100);
        ++next;
        book.remove(oldest++);
    }
    state.SetItemsProcessed(state.iterations() * 2);
}
BENCHMARK(BM_BookAddRemove)->Arg(1'000)->Arg(100'000);

// Random limit orders around a fixed mid, plus a cancel of the order from 1000 ids ago.
void BM_EngineRandomFlow(benchmark::State& state) {
    ob::MatchingEngine eng(1u << 20);
    std::vector<ob::Trade> trades;
    trades.reserve(256);
    if (eng.submit({1, ob::Side::Buy, ob::OrderType::Limit, 1, 1}, trades) != 1) {
        state.SkipWithError("MatchingEngine isn't implemented yet (phase 3)");
        return;
    }
    eng.cancel(1);

    struct Op {
        ob::Side side;
        ob::Price price;
        ob::Qty qty;
    };
    std::mt19937_64 rng(7);
    std::vector<Op> ops(kMask + 1);
    for (auto& op : ops) {
        op.side = (rng() & 1) ? ob::Side::Buy : ob::Side::Sell;
        op.price = static_cast<ob::Price>(9'990 + rng() % 21);
        op.qty = static_cast<ob::Qty>(1 + rng() % 100);
    }

    ob::OrderId id = 2;
    for (auto _ : state) {
        const Op& op = ops[id & kMask];
        trades.clear();
        eng.submit({id, op.side, ob::OrderType::Limit, op.price, op.qty}, trades);
        if (id > 1000) eng.cancel(id - 1000);
        ++id;
        benchmark::DoNotOptimize(trades.data());
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_EngineRandomFlow);

}  // namespace

// Phase 3: the real engine and the naive reference engine must agree on every trade and
// every book state, over long runs of random order flow.
#include <gtest/gtest.h>

#include <random>
#include <vector>

#include "engine/matching_engine.hpp"
#include "reference_engine.hpp"
#include "test_util.hpp"

using namespace ob;

namespace {

void run(std::uint64_t seed, int ops) {
    MatchingEngine eng;
    test::ReferenceEngine ref;
    std::mt19937_64 rng(seed);
    std::vector<OrderId> submitted;
    std::vector<Trade> got, want;
    OrderId next_id = 1;
    std::uint64_t total_trades = 0;

    // Prices cluster around 1000 so orders cross often.
    const auto price = [&] { return static_cast<Price>(990 + rng() % 21); };
    const auto qty = [&] { return static_cast<Qty>(1 + rng() % 100); };
    const auto side = [&] { return (rng() & 1) ? Side::Buy : Side::Sell; };

    for (int i = 0; i < ops; ++i) {
        got.clear();
        want.clear();
        const auto r = rng() % 100;
        if (r < 60 || submitted.empty()) {
            const NewOrder o{next_id++, side(), OrderType::Limit, price(), qty()};
            submitted.push_back(o.id);
            ASSERT_EQ(eng.submit(o, got), ref.submit(o, want)) << "seed " << seed << " op " << i;
        } else if (r < 70) {
            const NewOrder o{next_id++, side(), OrderType::Market, 0, qty()};
            ASSERT_EQ(eng.submit(o, got), ref.submit(o, want)) << "seed " << seed << " op " << i;
        } else if (r < 90) {
            const OrderId id = submitted[rng() % submitted.size()];  // may be filled already
            ASSERT_EQ(eng.cancel(id), ref.cancel(id)) << "seed " << seed << " op " << i;
        } else {
            const OrderId id = submitted[rng() % submitted.size()];
            const Price p = price();
            const Qty q = qty();
            ASSERT_EQ(eng.modify(id, p, q, got), ref.modify(id, p, q, want))
                << "seed " << seed << " op " << i;
        }
        ASSERT_EQ(got, want) << "seed " << seed << " op " << i;
        total_trades += got.size();

        if (i % 500 == 0) {
            ASSERT_EQ(eng.book().depth(Side::Buy), ref.depth(Side::Buy)) << "op " << i;
            ASSERT_EQ(eng.book().depth(Side::Sell), ref.depth(Side::Sell)) << "op " << i;
            ASSERT_EQ(eng.book().check_invariants(), "") << "op " << i;
            ASSERT_FALSE(eng.book().crossed()) << "op " << i;
        }
    }
    EXPECT_EQ(eng.book().depth(Side::Buy), ref.depth(Side::Buy));
    EXPECT_EQ(eng.book().depth(Side::Sell), ref.depth(Side::Sell));
    // Two engines that both do nothing would "agree". Make sure real matching happened.
    EXPECT_GT(total_trades, static_cast<std::uint64_t>(ops / 10)) << "seed " << seed;
}

}  // namespace

TEST(EngineDifferential, Seed1) { run(1, 20'000); }
TEST(EngineDifferential, Seed2) { run(2, 20'000); }
TEST(EngineDifferential, Seed3) { run(3, 20'000); }

// Phase 2: the order book on its own (no ITCH, no matching).
#include <gtest/gtest.h>

#include <random>
#include <vector>

#include "book/order_book.hpp"
#include "test_util.hpp"

using namespace ob;

class OrderBookTest : public ::testing::Test {
protected:
    OrderPool pool;
    OrderBook book{pool};

    void TearDown() override { EXPECT_EQ(book.check_invariants(), ""); }
};

TEST_F(OrderBookTest, StartsEmpty) {
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_FALSE(book.best_ask().has_value());
    EXPECT_EQ(book.front(Side::Buy), nullptr);
    EXPECT_EQ(book.order_count(), 0u);
}

TEST_F(OrderBookTest, AddSetsBestBidAndAsk) {
    ASSERT_TRUE(book.add(1, Side::Buy, 100, 10));
    ASSERT_TRUE(book.add(2, Side::Buy, 101, 5));
    ASSERT_TRUE(book.add(3, Side::Sell, 105, 7));
    ASSERT_TRUE(book.add(4, Side::Sell, 103, 2));
    EXPECT_EQ(book.best_bid(), (LevelView{101, 5, 1}));
    EXPECT_EQ(book.best_ask(), (LevelView{103, 2, 1}));
    EXPECT_EQ(book.order_count(), 4u);
    EXPECT_FALSE(book.crossed());
}

TEST_F(OrderBookTest, RejectsDuplicateIdAndZeroQty) {
    ASSERT_TRUE(book.add(1, Side::Buy, 100, 10));
    EXPECT_FALSE(book.add(1, Side::Sell, 200, 5));
    EXPECT_FALSE(book.add(2, Side::Buy, 100, 0));
    EXPECT_EQ(book.order_count(), 1u);
    EXPECT_EQ(book.best_bid(), (LevelView{100, 10, 1}));
}

TEST_F(OrderBookTest, LevelAggregatesItsOrders) {
    book.add(1, Side::Sell, 200, 10);
    book.add(2, Side::Sell, 200, 20);
    book.add(3, Side::Sell, 200, 30);
    EXPECT_EQ(book.best_ask(), (LevelView{200, 60, 3}));
}

TEST_F(OrderBookTest, OldestOrderIsFrontOfLevel) {
    book.add(1, Side::Buy, 100, 10);
    book.add(2, Side::Buy, 100, 10);
    book.add(3, Side::Buy, 99, 10);
    ASSERT_NE(book.front(Side::Buy), nullptr);
    EXPECT_EQ(book.front(Side::Buy)->id, 1u);
    ASSERT_TRUE(book.remove(1));
    EXPECT_EQ(book.front(Side::Buy)->id, 2u);
    ASSERT_TRUE(book.remove(2));
    EXPECT_EQ(book.front(Side::Buy)->id, 3u);
}

TEST_F(OrderBookTest, PartialExecuteKeepsPriority) {
    book.add(1, Side::Buy, 100, 10);
    book.add(2, Side::Buy, 100, 10);
    ASSERT_TRUE(book.execute(1, 4));
    ASSERT_NE(book.find(1), nullptr);
    EXPECT_EQ(book.find(1)->qty, 6u);
    EXPECT_EQ(book.front(Side::Buy)->id, 1u);
    EXPECT_EQ(book.best_bid(), (LevelView{100, 16, 2}));
}

TEST_F(OrderBookTest, FullExecuteRemovesOrderAndEmptyLevel) {
    book.add(1, Side::Buy, 100, 10);
    book.add(2, Side::Buy, 99, 10);
    ASSERT_TRUE(book.execute(1, 10));
    EXPECT_EQ(book.find(1), nullptr);
    EXPECT_EQ(book.best_bid(), (LevelView{99, 10, 1}));
    EXPECT_EQ(pool.live(), 1u);
}

TEST_F(OrderBookTest, ExecutingMoreThanRemainingIsRejected) {
    book.add(1, Side::Sell, 100, 10);
    EXPECT_FALSE(book.execute(1, 11));
    EXPECT_EQ(book.find(1)->qty, 10u);
}

TEST_F(OrderBookTest, CancelIsPartialUntilNothingIsLeft) {
    book.add(1, Side::Sell, 100, 10);
    ASSERT_TRUE(book.cancel(1, 3));
    EXPECT_EQ(book.find(1)->qty, 7u);
    ASSERT_TRUE(book.cancel(1, 50));  // more than remaining: the whole order goes
    EXPECT_EQ(book.find(1), nullptr);
    EXPECT_FALSE(book.best_ask().has_value());
}

TEST_F(OrderBookTest, UnknownIdsAreRejected) {
    book.add(1, Side::Buy, 100, 10);
    EXPECT_FALSE(book.execute(99, 1));
    EXPECT_FALSE(book.cancel(99, 1));
    EXPECT_FALSE(book.remove(99));
    EXPECT_FALSE(book.replace(99, 100, 100, 10));
    EXPECT_EQ(book.order_count(), 1u);
}

TEST_F(OrderBookTest, ReplaceLosesTimePriority) {
    book.add(1, Side::Buy, 100, 10);
    book.add(2, Side::Buy, 100, 10);
    ASSERT_TRUE(book.replace(1, 3, 100, 10));
    EXPECT_EQ(book.find(1), nullptr);
    ASSERT_NE(book.find(3), nullptr);
    EXPECT_EQ(book.front(Side::Buy)->id, 2u);
    EXPECT_EQ(book.best_bid(), (LevelView{100, 20, 2}));
}

TEST_F(OrderBookTest, ReplaceCanMovePriceAndKeepsSide) {
    book.add(1, Side::Sell, 100, 10);
    book.add(2, Side::Sell, 100, 10);
    ASSERT_TRUE(book.replace(1, 3, 101, 4));
    EXPECT_EQ(book.find(3)->side, Side::Sell);
    EXPECT_EQ(book.depth(Side::Sell), (std::vector<LevelView>{{100, 10, 1}, {101, 4, 1}}));
}

TEST_F(OrderBookTest, ReplaceToAnExistingIdIsRejected) {
    book.add(1, Side::Buy, 100, 10);
    book.add(2, Side::Buy, 100, 10);
    EXPECT_FALSE(book.replace(1, 2, 101, 5));
    EXPECT_EQ(book.find(1)->qty, 10u);  // unchanged
}

TEST_F(OrderBookTest, DepthIsBestFirst) {
    book.add(1, Side::Buy, 100, 1);
    book.add(2, Side::Buy, 102, 2);
    book.add(3, Side::Buy, 101, 3);
    book.add(4, Side::Sell, 110, 4);
    book.add(5, Side::Sell, 108, 5);
    book.add(6, Side::Sell, 109, 6);
    EXPECT_EQ(book.depth(Side::Buy),
              (std::vector<LevelView>{{102, 2, 1}, {101, 3, 1}, {100, 1, 1}}));
    EXPECT_EQ(book.depth(Side::Sell),
              (std::vector<LevelView>{{108, 5, 1}, {109, 6, 1}, {110, 4, 1}}));
    EXPECT_EQ(book.depth(Side::Buy, 2).size(), 2u);
}

TEST_F(OrderBookTest, EveryOrderGoesBackToThePool) {
    for (OrderId id = 1; id <= 100; ++id) {
        ASSERT_TRUE(book.add(id, id % 2 ? Side::Buy : Side::Sell,
                             static_cast<Price>(id % 2 ? 100 - id % 10 : 200 + id % 10), 10));
    }
    EXPECT_EQ(pool.live(), 100u);
    for (OrderId id = 1; id <= 50; ++id) ASSERT_TRUE(book.remove(id));
    EXPECT_EQ(pool.live(), 50u);
}

TEST(OrderBookLifetime, DestructorReturnsRestingOrders) {
    OrderPool pool;
    {
        OrderBook book(pool);
        ASSERT_TRUE(book.add(1, Side::Buy, 100, 10));
        ASSERT_TRUE(book.add(2, Side::Sell, 101, 10));
        EXPECT_EQ(pool.live(), 2u);
    }
    EXPECT_EQ(pool.live(), 0u);
}

TEST_F(OrderBookTest, InvariantsHoldUnderRandomOperations) {
    std::mt19937_64 rng(7);
    std::vector<OrderId> live;
    OrderId next = 1;
    const auto price_for = [&](Side s) {
        return static_cast<Price>(s == Side::Buy ? 900 + rng() % 100 : 1000 + rng() % 100);
    };

    for (int i = 0; i < 20'000; ++i) {
        const auto r = rng() % 10;
        if (r < 5 || live.empty()) {
            const Side s = (rng() & 1) ? Side::Buy : Side::Sell;
            ASSERT_TRUE(book.add(next, s, price_for(s), static_cast<Qty>(1 + rng() % 500)));
            live.push_back(next++);
        } else {
            const std::size_t k = rng() % live.size();
            const OrderId id = live[k];
            const Order* o = book.find(id);
            ASSERT_NE(o, nullptr) << "order " << id << " should be resting";
            bool gone = false;
            if (r <= 6) {
                const auto q = static_cast<Qty>(1 + rng() % o->qty);
                gone = q == o->qty;
                ASSERT_TRUE(book.execute(id, q));
            } else if (r == 7) {
                const auto q = static_cast<Qty>(1 + rng() % (o->qty + 10));
                gone = q >= o->qty;
                ASSERT_TRUE(book.cancel(id, q));
            } else if (r == 8) {
                ASSERT_TRUE(book.remove(id));
                gone = true;
            } else {
                const Price p = price_for(o->side);
                ASSERT_TRUE(book.replace(id, next, p, static_cast<Qty>(1 + rng() % 500)));
                live[k] = next++;
            }
            if (gone) {
                live[k] = live.back();
                live.pop_back();
            }
        }
        if (i % 100 == 0) {
            ASSERT_EQ(book.check_invariants(), "") << "after operation " << i;
        }
    }
    EXPECT_EQ(book.order_count(), live.size());
    EXPECT_EQ(pool.live(), live.size());
}

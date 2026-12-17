// Phase 3: matching rules, one behaviour per test.
#include <gtest/gtest.h>

#include <vector>

#include "engine/matching_engine.hpp"
#include "test_util.hpp"

using namespace ob;

class EngineTest : public ::testing::Test {
protected:
    MatchingEngine eng;
    std::vector<Trade> trades;

    Qty limit(OrderId id, Side s, Price p, Qty q) {
        trades.clear();
        return eng.submit({id, s, OrderType::Limit, p, q}, trades);
    }
    Qty market(OrderId id, Side s, Qty q) {
        trades.clear();
        return eng.submit({id, s, OrderType::Market, 0, q}, trades);
    }
    bool modify(OrderId id, Price p, Qty q) {
        trades.clear();
        return eng.modify(id, p, q, trades);
    }
    const OrderBook& book() const { return eng.book(); }

    void TearDown() override {
        EXPECT_EQ(book().check_invariants(), "");
        EXPECT_FALSE(book().crossed());
    }
};

using T = std::vector<Trade>;

TEST_F(EngineTest, NonCrossingOrdersRest) {
    EXPECT_EQ(limit(1, Side::Buy, 100, 10), 10u);
    EXPECT_EQ(limit(2, Side::Sell, 101, 5), 5u);
    EXPECT_TRUE(trades.empty());
    EXPECT_EQ(book().best_bid(), (LevelView{100, 10, 1}));
    EXPECT_EQ(book().best_ask(), (LevelView{101, 5, 1}));
}

TEST_F(EngineTest, CrossingLimitTradesAtTheMakersPrice) {
    limit(1, Side::Sell, 101, 10);
    EXPECT_EQ(limit(2, Side::Buy, 103, 4), 0u);
    EXPECT_EQ(trades, (T{{2, 1, 101, 4, Side::Buy}}));
    EXPECT_EQ(book().best_ask(), (LevelView{101, 6, 1}));
    EXPECT_FALSE(book().best_bid().has_value());
}

TEST_F(EngineTest, SweepsLevelsInPriceOrderAndRestsTheRemainder) {
    limit(1, Side::Sell, 102, 5);
    limit(2, Side::Sell, 101, 5);
    limit(3, Side::Sell, 103, 5);
    EXPECT_EQ(limit(4, Side::Buy, 102, 12), 2u);
    EXPECT_EQ(trades, (T{{4, 2, 101, 5, Side::Buy}, {4, 1, 102, 5, Side::Buy}}));
    EXPECT_EQ(book().best_bid(), (LevelView{102, 2, 1}));
    EXPECT_EQ(book().best_ask(), (LevelView{103, 5, 1}));
}

TEST_F(EngineTest, OldestMakerFillsFirstWithinALevel) {
    limit(1, Side::Sell, 101, 5);
    limit(2, Side::Sell, 101, 5);
    limit(3, Side::Sell, 101, 5);
    EXPECT_EQ(limit(4, Side::Buy, 101, 7), 0u);
    EXPECT_EQ(trades, (T{{4, 1, 101, 5, Side::Buy}, {4, 2, 101, 2, Side::Buy}}));
    ASSERT_NE(book().front(Side::Sell), nullptr);
    EXPECT_EQ(book().front(Side::Sell)->id, 2u);
    EXPECT_EQ(book().front(Side::Sell)->qty, 3u);
}

TEST_F(EngineTest, SellsMatchAgainstBids) {
    limit(1, Side::Buy, 100, 5);
    limit(2, Side::Buy, 99, 5);
    EXPECT_EQ(limit(3, Side::Sell, 99, 8), 0u);
    EXPECT_EQ(trades, (T{{3, 1, 100, 5, Side::Sell}, {3, 2, 99, 3, Side::Sell}}));
    EXPECT_EQ(book().best_bid(), (LevelView{99, 2, 1}));
}

TEST_F(EngineTest, MarketOrderNeverRests) {
    limit(1, Side::Sell, 101, 5);
    EXPECT_EQ(market(2, Side::Buy, 8), 0u);
    EXPECT_EQ(trades, (T{{2, 1, 101, 5, Side::Buy}}));
    EXPECT_EQ(book().order_count(), 0u);
}

TEST_F(EngineTest, MarketOrderIntoAnEmptyBookDoesNothing) {
    EXPECT_EQ(market(1, Side::Sell, 10), 0u);
    EXPECT_TRUE(trades.empty());
    EXPECT_EQ(book().order_count(), 0u);
}

TEST_F(EngineTest, RejectsDuplicateIdAndZeroQty) {
    limit(1, Side::Buy, 100, 10);
    EXPECT_EQ(limit(1, Side::Sell, 90, 5), 0u);  // would cross, but the id is taken
    EXPECT_TRUE(trades.empty());
    EXPECT_EQ(limit(2, Side::Buy, 100, 0), 0u);
    EXPECT_EQ(book().best_bid(), (LevelView{100, 10, 1}));
    EXPECT_FALSE(book().best_ask().has_value());
}

TEST_F(EngineTest, CancelRemovesARestingOrder) {
    limit(1, Side::Buy, 100, 10);
    EXPECT_TRUE(eng.cancel(1));
    EXPECT_FALSE(eng.cancel(1));
    EXPECT_EQ(book().order_count(), 0u);
}

TEST_F(EngineTest, FilledOrderCannotBeCancelled) {
    limit(1, Side::Sell, 100, 5);
    limit(2, Side::Buy, 100, 5);
    EXPECT_FALSE(eng.cancel(1));
    EXPECT_FALSE(eng.cancel(2));
}

TEST_F(EngineTest, ShrinkingKeepsTimePriority) {
    limit(1, Side::Buy, 100, 10);
    limit(2, Side::Buy, 100, 10);
    EXPECT_TRUE(modify(1, 100, 4));
    EXPECT_TRUE(trades.empty());
    EXPECT_EQ(book().front(Side::Buy)->id, 1u);
    EXPECT_EQ(book().front(Side::Buy)->qty, 4u);
}

TEST_F(EngineTest, GrowingLosesTimePriority) {
    limit(1, Side::Buy, 100, 10);
    limit(2, Side::Buy, 100, 10);
    EXPECT_TRUE(modify(1, 100, 15));
    EXPECT_EQ(book().front(Side::Buy)->id, 2u);
    EXPECT_EQ(book().best_bid(), (LevelView{100, 25, 2}));
}

TEST_F(EngineTest, RepricingLosesTimePriority) {
    limit(1, Side::Sell, 105, 10);
    limit(2, Side::Sell, 104, 10);
    EXPECT_TRUE(modify(2, 105, 10));
    EXPECT_EQ(book().front(Side::Sell)->id, 1u);
    EXPECT_EQ(book().best_ask(), (LevelView{105, 20, 2}));
}

TEST_F(EngineTest, RepricingAcrossTheSpreadTrades) {
    limit(1, Side::Sell, 105, 5);
    limit(2, Side::Buy, 100, 8);
    EXPECT_TRUE(modify(2, 105, 8));
    EXPECT_EQ(trades, (T{{2, 1, 105, 5, Side::Buy}}));
    EXPECT_EQ(book().best_bid(), (LevelView{105, 3, 1}));
    EXPECT_FALSE(book().best_ask().has_value());
}

TEST_F(EngineTest, ModifyToZeroCancels) {
    limit(1, Side::Buy, 100, 10);
    EXPECT_TRUE(modify(1, 100, 0));
    EXPECT_EQ(book().order_count(), 0u);
}

TEST_F(EngineTest, ModifyUnknownOrderFails) {
    EXPECT_FALSE(modify(42, 100, 10));
    EXPECT_EQ(book().order_count(), 0u);
}

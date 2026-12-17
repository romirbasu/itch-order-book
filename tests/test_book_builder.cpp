// Phase 2: rebuilding books from an ITCH stream (needs the phase 1 parser).
#include <gtest/gtest.h>

#include <vector>

#include "book/book_builder.hpp"
#include "itch/parser.hpp"
#include "itch_builder.hpp"
#include "test_util.hpp"

using namespace ob;
using ob::test::ItchBuilder;

namespace {

void feed(BookBuilder& builder, const ItchBuilder& b) {
    itch::Parser p(b.span());
    itch::Msg m;
    while (p.next(m)) builder.apply(m);
}

}  // namespace

TEST(BookBuilder, RebuildsABookFromAnItchStream) {
    ItchBuilder b;
    b.stock_directory(7, "MSFT")
        .add_order(7, 1, 1, Side::Buy, 100, "MSFT", 4'000'000)
        .add_order(7, 2, 2, Side::Buy, 200, "MSFT", 4'001'000)
        .add_order(7, 3, 3, Side::Sell, 50, "MSFT", 4'002'000)
        .order_executed(7, 4, 2, 50, 9001)         // order 2: 150 left
        .order_cancel(7, 5, 1, 40)                 // order 1: 60 left
        .order_replace(7, 6, 3, 4, 80, 4'003'000)  // order 3 becomes order 4 at $400.30
        .add_order(7, 7, 5, Side::Sell, 10, "MSFT", 4'002'500)
        .order_delete(7, 8, 5);

    BookBuilder builder;
    feed(builder, b);

    EXPECT_EQ(builder.symbol(7), "MSFT");
    EXPECT_EQ(builder.find_locate("MSFT"), Locate{7});
    const OrderBook* book = builder.book(7);
    ASSERT_NE(book, nullptr);
    EXPECT_EQ(book->depth(Side::Buy),
              (std::vector<LevelView>{{4'001'000, 150, 1}, {4'000'000, 60, 1}}));
    EXPECT_EQ(book->depth(Side::Sell), (std::vector<LevelView>{{4'003'000, 80, 1}}));
    EXPECT_EQ(book->check_invariants(), "");
    EXPECT_FALSE(book->crossed());

    EXPECT_EQ(builder.stats().messages, 9u);
    EXPECT_EQ(builder.stats().book_updates, 8u);
    EXPECT_EQ(builder.stats().unknown_order, 0u);
}

TEST(BookBuilder, ExecutionWithPriceAndMpidAddWorkLikeTheirPlainVersions) {
    ItchBuilder b;
    b.add_order_mpid(2, 1, 10, Side::Sell, 100, "IBM", 1'300'000, "MSCO")
        .order_executed_with_price(2, 2, 10, 30, 1, 1'299'900);

    BookBuilder builder;
    feed(builder, b);

    const OrderBook* book = builder.book(2);
    ASSERT_NE(book, nullptr);
    // The order rests at its own limit price; C's execution price doesn't move it.
    EXPECT_EQ(book->best_ask(), (LevelView{1'300'000, 70, 1}));
}

TEST(BookBuilder, KeepsEachSymbolSeparate) {
    ItchBuilder b;
    b.stock_directory(1, "AAA")
        .stock_directory(2, "BBB")
        .add_order(1, 1, 100, Side::Buy, 10, "AAA", 500)
        .add_order(2, 2, 200, Side::Buy, 20, "BBB", 500)
        .order_delete(1, 3, 100);

    BookBuilder builder;
    feed(builder, b);

    ASSERT_NE(builder.book(1), nullptr);
    ASSERT_NE(builder.book(2), nullptr);
    EXPECT_FALSE(builder.book(1)->best_bid().has_value());
    EXPECT_EQ(builder.book(2)->best_bid(), (LevelView{500, 20, 1}));
    EXPECT_EQ(builder.find_locate("BBB"), Locate{2});
    EXPECT_FALSE(builder.find_locate("CCC").has_value());
}

TEST(BookBuilder, CountsUpdatesForUnknownOrders) {
    ItchBuilder b;
    b.add_order(1, 1, 1, Side::Buy, 10, "X", 100)
        .order_executed(1, 2, 999, 5, 1)
        .order_delete(1, 3, 998);

    BookBuilder builder;
    feed(builder, b);

    EXPECT_EQ(builder.stats().unknown_order, 2u);
    EXPECT_EQ(builder.stats().book_updates, 1u);
    ASSERT_NE(builder.book(1), nullptr);
    EXPECT_EQ(builder.book(1)->best_bid(), (LevelView{100, 10, 1}));
}

TEST(BookBuilder, IgnoresMessagesThatDontTouchTheBook) {
    ItchBuilder b;
    b.system_event(0, 1, 'O')
        .add_order(1, 2, 1, Side::Sell, 10, "X", 100)
        .raw('P', 44, 1, 3)
        .raw('I', 50, 1, 4)
        .system_event(0, 5, 'C');

    BookBuilder builder;
    feed(builder, b);

    EXPECT_EQ(builder.stats().messages, 5u);
    EXPECT_EQ(builder.stats().book_updates, 1u);
    ASSERT_NE(builder.book(1), nullptr);
    EXPECT_EQ(builder.book(1)->best_ask(), (LevelView{100, 10, 1}));
}

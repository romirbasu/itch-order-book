// Phase 1: ITCH framing and decoding.
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "itch/parser.hpp"
#include "itch_builder.hpp"
#include "test_util.hpp"

using namespace ob;
using namespace ob::itch;
using ob::test::ItchBuilder;

namespace {

std::vector<Msg> parse_all(std::span<const std::byte> bytes) {
    Parser p(bytes);
    std::vector<Msg> out;
    Msg m;
    while (p.next(m)) out.push_back(m);
    return out;
}

std::string sym(const Msg& m) { return std::string(m.symbol.data(), m.symbol.size()); }

constexpr Timestamp k0930 = 34'200'000'000'000ull;  // 09:30:00 in ns since midnight

}  // namespace

TEST(Parser, EmptyBufferHasNoMessages) {
    EXPECT_TRUE(parse_all({}).empty());
}

TEST(Parser, DecodesAddOrder) {
    ItchBuilder b;
    b.add_order(42, k0930 + 123, 1001, Side::Sell, 300, "AAPL", 1'503'500);
    const auto msgs = parse_all(b.span());
    ASSERT_EQ(msgs.size(), 1u);
    const Msg& m = msgs[0];
    EXPECT_EQ(m.type, MsgType::AddOrder);
    EXPECT_EQ(m.locate, 42u);
    EXPECT_EQ(m.ts, k0930 + 123);
    EXPECT_EQ(m.order_id, 1001u);
    EXPECT_EQ(m.side, Side::Sell);
    EXPECT_EQ(m.qty, 300u);
    EXPECT_EQ(m.price, 1'503'500u);  // $150.3500
    EXPECT_EQ(sym(m), "AAPL    ");
}

TEST(Parser, DecodesAddOrderWithMpid) {
    ItchBuilder b;
    b.add_order_mpid(7, k0930, 55, Side::Buy, 100, "MSFT", 4'000'100, "GSCO");
    const auto msgs = parse_all(b.span());
    ASSERT_EQ(msgs.size(), 1u);
    EXPECT_EQ(msgs[0].type, MsgType::AddOrderMpid);
    EXPECT_EQ(msgs[0].order_id, 55u);
    EXPECT_EQ(msgs[0].side, Side::Buy);
    EXPECT_EQ(msgs[0].qty, 100u);
    EXPECT_EQ(msgs[0].price, 4'000'100u);
    EXPECT_EQ(sym(msgs[0]), "MSFT    ");
}

TEST(Parser, DecodesExecutions) {
    ItchBuilder b;
    b.order_executed(3, k0930 + 1, 77, 40, 9001)
        .order_executed_with_price(3, k0930 + 2, 78, 15, 9002, 1'234'500);
    const auto msgs = parse_all(b.span());
    ASSERT_EQ(msgs.size(), 2u);

    EXPECT_EQ(msgs[0].type, MsgType::OrderExecuted);
    EXPECT_EQ(msgs[0].locate, 3u);
    EXPECT_EQ(msgs[0].ts, k0930 + 1);
    EXPECT_EQ(msgs[0].order_id, 77u);
    EXPECT_EQ(msgs[0].qty, 40u);

    EXPECT_EQ(msgs[1].type, MsgType::OrderExecutedPrice);
    EXPECT_EQ(msgs[1].order_id, 78u);
    EXPECT_EQ(msgs[1].qty, 15u);
    EXPECT_EQ(msgs[1].price, 1'234'500u);
}

TEST(Parser, DecodesCancelDeleteReplace) {
    ItchBuilder b;
    b.order_cancel(9, 1, 500, 25).order_delete(9, 2, 501).order_replace(9, 3, 502, 503, 60, 99'900);
    const auto msgs = parse_all(b.span());
    ASSERT_EQ(msgs.size(), 3u);

    EXPECT_EQ(msgs[0].type, MsgType::OrderCancel);
    EXPECT_EQ(msgs[0].order_id, 500u);
    EXPECT_EQ(msgs[0].qty, 25u);

    EXPECT_EQ(msgs[1].type, MsgType::OrderDelete);
    EXPECT_EQ(msgs[1].order_id, 501u);

    EXPECT_EQ(msgs[2].type, MsgType::OrderReplace);
    EXPECT_EQ(msgs[2].order_id, 502u);
    EXPECT_EQ(msgs[2].new_order_id, 503u);
    EXPECT_EQ(msgs[2].qty, 60u);
    EXPECT_EQ(msgs[2].price, 99'900u);
}

TEST(Parser, DecodesStockDirectoryAndSystemEvent) {
    ItchBuilder b;
    b.system_event(0, 100, 'O').stock_directory(13, "QQQ");
    const auto msgs = parse_all(b.span());
    ASSERT_EQ(msgs.size(), 2u);
    EXPECT_EQ(msgs[0].type, MsgType::SystemEvent);
    EXPECT_EQ(msgs[0].ts, 100u);
    EXPECT_EQ(msgs[0].event_code, 'O');
    EXPECT_EQ(msgs[1].type, MsgType::StockDirectory);
    EXPECT_EQ(msgs[1].locate, 13u);
    EXPECT_EQ(sym(msgs[1]), "QQQ     ");
}

TEST(Parser, DecodesCrossTrade) {
    ItchBuilder b;
    b.cross_trade(7, 57'600'000'000'000, 1'234'567, "AAPL", 1'652'500, 42, 'C')
        .cross_trade(7, 1, 5'000'000'000ull, "AAPL", 1, 43, 'O');  // > 2^32 shares
    const auto msgs = parse_all(b.span());
    ASSERT_EQ(msgs.size(), 2u);
    EXPECT_EQ(msgs[0].type, MsgType::CrossTrade);
    EXPECT_EQ(msgs[0].locate, 7u);
    EXPECT_EQ(msgs[0].ts, 57'600'000'000'000u);
    EXPECT_EQ(msgs[0].qty, 1'234'567u);
    EXPECT_EQ(sym(msgs[0]), "AAPL    ");
    EXPECT_EQ(msgs[0].price, 1'652'500u);
    EXPECT_EQ(msgs[0].cross_type, 'C');
    EXPECT_EQ(msgs[1].qty, 0xFFFFFFFFu);  // saturates instead of wrapping
    EXPECT_EQ(msgs[1].cross_type, 'O');
}

TEST(Parser, PassesThroughMessagesTheBookIgnores) {
    ItchBuilder b;
    b.add_order(1, 1, 1, Side::Buy, 10, "A", 100)
        .raw('P', 44, 1, 2)   // trade (non-cross): real type, the book doesn't use it
        .raw('Z', 14, 1, 3)   // not an ITCH type at all: skip it using the length prefix
        .add_order(1, 4, 2, Side::Sell, 20, "A", 200);
    const auto msgs = parse_all(b.span());
    ASSERT_EQ(msgs.size(), 4u);
    EXPECT_EQ(msgs[1].type, MsgType::Trade);
    EXPECT_EQ(msgs[1].ts, 2u);
    EXPECT_EQ(msgs[2].type, static_cast<MsgType>('Z'));
    EXPECT_EQ(msgs[3].type, MsgType::AddOrder);
    EXPECT_EQ(msgs[3].order_id, 2u);
    EXPECT_EQ(msgs[3].qty, 20u);
}

TEST(Parser, ShortMessageDoesNotReadPastItsLength) {
    ItchBuilder b;
    b.raw('A', 20, 5, 77)  // claims to be an Add Order but is only 20 bytes long
        .order_delete(5, 78, 9);
    const auto msgs = parse_all(b.span());
    ASSERT_EQ(msgs.size(), 2u);
    EXPECT_EQ(msgs[0].type, MsgType::AddOrder);
    EXPECT_EQ(msgs[0].order_id, 0u);  // body not decoded
    EXPECT_EQ(msgs[0].ts, 77u);       // header still is
    EXPECT_EQ(msgs[1].order_id, 9u);
}

TEST(Parser, StopsCleanlyAtTheEnd) {
    ItchBuilder b;
    b.order_delete(1, 1, 1).order_delete(1, 2, 2);
    Parser p(b.span());
    Msg m;
    EXPECT_TRUE(p.next(m));
    EXPECT_TRUE(p.next(m));
    EXPECT_FALSE(p.next(m));
    EXPECT_FALSE(p.next(m));
    EXPECT_EQ(p.offset(), p.size());
}

TEST(Parser, TruncatedMessageIsNotDecoded) {
    ItchBuilder b;
    b.add_order(1, 1, 1, Side::Buy, 10, "A", 100).add_order(1, 2, 2, Side::Buy, 10, "A", 100);
    b.truncate(5);  // second message loses its last 5 bytes
    Parser p(b.span());
    Msg m;
    EXPECT_TRUE(p.next(m));
    EXPECT_EQ(m.order_id, 1u);
    EXPECT_FALSE(p.next(m));
    EXPECT_EQ(p.offset(), 2u + 36u);  // didn't move past the start of the broken message
}

TEST(Parser, TruncatedLengthPrefixIsNotDecoded) {
    ItchBuilder b;
    b.order_delete(1, 1, 1).order_delete(1, 2, 2);
    b.truncate(2 + 19 - 1);  // only one byte of the second length prefix is left
    Parser p(b.span());
    Msg m;
    EXPECT_TRUE(p.next(m));
    EXPECT_FALSE(p.next(m));
    EXPECT_EQ(p.offset(), 2u + 19u);
}

// Phase 0: checks the scaffolding itself (endian helpers, the spec length table, the test
// message builder). These pass from day one; if one breaks, fix it before trusting others.
#include <gtest/gtest.h>

#include <string>

#include "common/endian.hpp"
#include "itch/messages.hpp"
#include "itch_builder.hpp"

using namespace ob;

TEST(Endian, LoadsBigEndian) {
    std::byte b[8];
    for (int i = 0; i < 8; ++i) b[i] = std::byte{static_cast<unsigned char>(i + 1)};
    EXPECT_EQ(be::u16(b), 0x0102u);
    EXPECT_EQ(be::u32(b), 0x01020304u);
    EXPECT_EQ(be::u48(b), 0x010203040506ull);
    EXPECT_EQ(be::u64(b), 0x0102030405060708ull);
}

TEST(Endian, StoreThenLoadRoundTrips) {
    std::byte b[8]{};
    be::store<std::uint32_t>(b, 0xDEADBEEFu);
    EXPECT_EQ(be::u32(b), 0xDEADBEEFu);
    EXPECT_EQ(b[0], std::byte{0xDE});
    be::store48(b, 0x0000123456789ABCull);
    EXPECT_EQ(be::u48(b), 0x0000123456789ABCull);
}

TEST(ExpectedLength, MatchesSpecForBookMessages) {
    EXPECT_EQ(itch::expected_length('A'), 36u);
    EXPECT_EQ(itch::expected_length('F'), 40u);
    EXPECT_EQ(itch::expected_length('E'), 31u);
    EXPECT_EQ(itch::expected_length('C'), 36u);
    EXPECT_EQ(itch::expected_length('X'), 23u);
    EXPECT_EQ(itch::expected_length('D'), 19u);
    EXPECT_EQ(itch::expected_length('U'), 35u);
    EXPECT_EQ(itch::expected_length('Z'), 0u);
}

// Walks the builder's output by length prefix and checks every message has its spec length.
TEST(ItchBuilder, EveryMessageHasItsSpecLength) {
    test::ItchBuilder b;
    b.system_event(0, 1, 'O')
        .stock_directory(1, "AAPL")
        .add_order(1, 2, 10, Side::Buy, 100, "AAPL", 1'500'000)
        .add_order_mpid(1, 3, 11, Side::Sell, 100, "AAPL", 1'510'000, "GSCO")
        .order_executed(1, 4, 10, 50, 1)
        .order_executed_with_price(1, 5, 10, 50, 2, 1'499'900)
        .order_cancel(1, 6, 11, 10)
        .order_replace(1, 7, 11, 12, 90, 1'505'000)
        .order_delete(1, 8, 12);

    const std::string expected_types = "SRAFECXUD";
    const auto bytes = b.span();
    std::size_t pos = 0;
    std::string types;
    while (pos < bytes.size()) {
        const std::size_t len = be::u16(bytes.data() + pos);
        const char type = static_cast<char>(bytes[pos + 2]);
        EXPECT_EQ(len, itch::expected_length(type)) << "type " << type;
        types += type;
        pos += 2 + len;
    }
    EXPECT_EQ(pos, bytes.size());
    EXPECT_EQ(types, expected_types);
}

TEST(Msg, FitsInOneCacheLine) {
    EXPECT_LE(sizeof(itch::Msg), kCacheLine);
    EXPECT_TRUE(std::is_trivially_copyable_v<itch::Msg>);
}

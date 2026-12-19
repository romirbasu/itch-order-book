#pragma once
// Test helper: encodes ITCH 5.0 messages, each with its 2-byte length prefix, into a byte
// buffer. Parser and book tests use it instead of the multi-GB sample file.
// Offsets follow the Nasdaq TotalView-ITCH 5.0 spec, section 4.
#include <cstddef>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "common/endian.hpp"
#include "common/types.hpp"
#include "itch/messages.hpp"

namespace ob::test {

class ItchBuilder {
public:
    ItchBuilder& system_event(Locate locate, Timestamp ts, char code) {
        std::byte* p = begin('S', locate, ts);
        p[11] = to_byte(code);
        return *this;
    }

    ItchBuilder& stock_directory(Locate locate, std::string_view symbol) {
        std::byte* p = begin('R', locate, 0);
        put_symbol(p + 11, symbol);
        return *this;
    }

    ItchBuilder& add_order(Locate locate, Timestamp ts, OrderId ref, Side side, Qty shares,
                           std::string_view symbol, Price price) {
        std::byte* p = begin('A', locate, ts);
        put_add_fields(p, ref, side, shares, symbol, price);
        return *this;
    }

    ItchBuilder& add_order_mpid(Locate locate, Timestamp ts, OrderId ref, Side side, Qty shares,
                                std::string_view symbol, Price price, std::string_view mpid) {
        std::byte* p = begin('F', locate, ts);
        put_add_fields(p, ref, side, shares, symbol, price);
        put_padded(p + 36, mpid, 4);
        return *this;
    }

    ItchBuilder& order_executed(Locate locate, Timestamp ts, OrderId ref, Qty shares,
                                std::uint64_t match) {
        std::byte* p = begin('E', locate, ts);
        be::store<std::uint64_t>(p + 11, ref);
        be::store<std::uint32_t>(p + 19, shares);
        be::store<std::uint64_t>(p + 23, match);
        return *this;
    }

    ItchBuilder& order_executed_with_price(Locate locate, Timestamp ts, OrderId ref, Qty shares,
                                           std::uint64_t match, Price price,
                                           char printable = 'Y') {
        std::byte* p = begin('C', locate, ts);
        be::store<std::uint64_t>(p + 11, ref);
        be::store<std::uint32_t>(p + 19, shares);
        be::store<std::uint64_t>(p + 23, match);
        p[31] = to_byte(printable);
        be::store<std::uint32_t>(p + 32, price);
        return *this;
    }

    ItchBuilder& order_cancel(Locate locate, Timestamp ts, OrderId ref, Qty shares) {
        std::byte* p = begin('X', locate, ts);
        be::store<std::uint64_t>(p + 11, ref);
        be::store<std::uint32_t>(p + 19, shares);
        return *this;
    }

    ItchBuilder& order_delete(Locate locate, Timestamp ts, OrderId ref) {
        std::byte* p = begin('D', locate, ts);
        be::store<std::uint64_t>(p + 11, ref);
        return *this;
    }

    ItchBuilder& order_replace(Locate locate, Timestamp ts, OrderId original, OrderId replacement,
                               Qty shares, Price price) {
        std::byte* p = begin('U', locate, ts);
        be::store<std::uint64_t>(p + 11, original);
        be::store<std::uint64_t>(p + 19, replacement);
        be::store<std::uint32_t>(p + 27, shares);
        be::store<std::uint32_t>(p + 31, price);
        return *this;
    }

    ItchBuilder& cross_trade(Locate locate, Timestamp ts, std::uint64_t shares,
                             std::string_view symbol, Price price, std::uint64_t match,
                             char cross_type) {
        std::byte* p = begin('Q', locate, ts);
        be::store<std::uint64_t>(p + 11, shares);
        put_symbol(p + 19, symbol);
        be::store<std::uint32_t>(p + 27, price);
        be::store<std::uint64_t>(p + 31, match);
        p[39] = to_byte(cross_type);
        return *this;
    }

    // Any message as header plus zeroed body, e.g. raw('P', 44) for a trade the book ignores,
    // or an invented type to check that the parser skips unknown messages by length.
    ItchBuilder& raw(char type, std::size_t len, Locate locate = 0, Timestamp ts = 0) {
        begin(type, len, locate, ts);
        return *this;
    }

    // Drop the last n bytes, to simulate a truncated file.
    ItchBuilder& truncate(std::size_t n) {
        buf_.resize(n >= buf_.size() ? 0 : buf_.size() - n);
        return *this;
    }

    void clear() noexcept { buf_.clear(); }

    [[nodiscard]] std::span<const std::byte> span() const noexcept { return buf_; }
    [[nodiscard]] std::size_t size() const noexcept { return buf_.size(); }

private:
    static std::byte to_byte(char c) { return std::byte{static_cast<unsigned char>(c)}; }

    std::byte* begin(char type, Locate locate, Timestamp ts) {
        return begin(type, itch::expected_length(type), locate, ts);
    }

    std::byte* begin(char type, std::size_t len, Locate locate, Timestamp ts) {
        if (len < 11) throw std::invalid_argument("ITCH messages are at least 11 bytes");
        const std::size_t start = buf_.size();
        buf_.resize(start + 2 + len);
        std::byte* prefix = buf_.data() + start;
        be::store<std::uint16_t>(prefix, static_cast<std::uint16_t>(len));
        std::byte* p = prefix + 2;
        p[0] = to_byte(type);
        be::store<std::uint16_t>(p + 1, locate);
        be::store<std::uint16_t>(p + 3, 0);  // tracking number
        be::store48(p + 5, ts);
        return p;
    }

    static void put_add_fields(std::byte* p, OrderId ref, Side side, Qty shares,
                               std::string_view symbol, Price price) {
        be::store<std::uint64_t>(p + 11, ref);
        p[19] = to_byte(side == Side::Buy ? 'B' : 'S');
        be::store<std::uint32_t>(p + 20, shares);
        put_symbol(p + 24, symbol);
        be::store<std::uint32_t>(p + 32, price);
    }

    static void put_symbol(std::byte* p, std::string_view s) { put_padded(p, s, 8); }

    static void put_padded(std::byte* p, std::string_view s, std::size_t width) {
        for (std::size_t i = 0; i < width; ++i) p[i] = to_byte(i < s.size() ? s[i] : ' ');
    }

    std::vector<std::byte> buf_;
};

}  // namespace ob::test

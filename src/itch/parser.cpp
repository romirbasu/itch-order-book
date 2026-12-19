#include "itch/parser.hpp"

#include <cstring>

#include "common/endian.hpp"

namespace ob::itch {

Msg decode(const std::byte* p, std::size_t len) noexcept {
    Msg m{};
    const char t = static_cast<char>(p[0]);
    m.type = static_cast<MsgType>(t);
    // Never read past the message: a header that's too short, or a known type whose length
    // disagrees with the spec, yields only what can be read safely.
    if (len < 11) return m;
    m.locate = be::u16(p + 1);
    m.ts = be::u48(p + 5);
    const auto side = [](std::byte b) {
        return static_cast<char>(b) == 'B' ? Side::Buy : Side::Sell;
    };
    if (len < expected_length(t)) return m;
    switch (t) {
        case 'A':
        case 'F':
            m.order_id = be::u64(p + 11);
            m.side = side(p[19]);
            m.qty = be::u32(p + 20);
            std::memcpy(m.symbol.data(), p + 24, 8);
            m.price = be::u32(p + 32);
            break;
        case 'E':
            m.order_id = be::u64(p + 11);
            m.qty = be::u32(p + 19);
            break;
        case 'C':
            m.order_id = be::u64(p + 11);
            m.qty = be::u32(p + 19);
            m.price = be::u32(p + 32);
            break;
        case 'X':
            m.order_id = be::u64(p + 11);
            m.qty = be::u32(p + 19);
            break;
        case 'D':
            m.order_id = be::u64(p + 11);
            break;
        case 'U':
            m.order_id = be::u64(p + 11);
            m.new_order_id = be::u64(p + 19);
            m.qty = be::u32(p + 27);
            m.price = be::u32(p + 31);
            break;
        case 'Q': {
            // Cross trade: the opening/closing auction print. Shares is 64-bit on the wire;
            // no single cross comes near 2^32 shares, but saturate rather than wrap.
            const std::uint64_t shares = be::u64(p + 11);
            m.qty = shares > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<Qty>(shares);
            std::memcpy(m.symbol.data(), p + 19, 8);
            m.price = be::u32(p + 27);
            m.cross_type = static_cast<char>(p[39]);
            break;
        }
        case 'R':
            std::memcpy(m.symbol.data(), p + 11, 8);
            break;
        case 'S':
            m.event_code = static_cast<char>(p[11]);
            break;
        default:
            break;
    }
    return m;
}

bool Parser::next(Msg& out) noexcept {
    if (buf_.size() - pos_ < 2) return false;
    const std::size_t len = be::u16(buf_.data() + pos_);
    if (buf_.size() - pos_ - 2 < len) return false;
    out = decode(buf_.data() + pos_ + 2, len);
    pos_ += 2 + len;
    return true;
}

}  // namespace ob::itch

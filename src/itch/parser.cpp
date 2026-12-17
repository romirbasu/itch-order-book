#include "itch/parser.hpp"

#include "common/endian.hpp"

namespace ob::itch {

// TODO(phase 1): decode the common header, then each message type the book needs.
//
// Every message starts with the same 11 bytes:
//   offset 0   type             1 byte
//   offset 1   stock locate     2 bytes   be::u16
//   offset 3   tracking number  2 bytes   (not needed)
//   offset 5   timestamp        6 bytes   be::u48
//
// Worked example, Add Order 'A' (36 bytes):
//   offset 11  order ref        8 bytes   be::u64
//   offset 19  side             1 byte    'B' or 'S'
//   offset 20  shares           4 bytes   be::u32
//   offset 24  stock            8 bytes   space-padded ASCII
//   offset 32  price            4 bytes   be::u32, 4 implied decimals
//
// Work out F E C X D U R S from section 4 of the spec. The test helper
// tests/itch_builder.hpp encodes them, so the tests will tell you if an offset is off.
Msg decode(const std::byte* p, std::size_t len) noexcept {
    Msg m{};
    return m;
}

// TODO(phase 1): read the 2-byte length at pos_, check that the whole message fits in what's
// left of buf_, decode it, then advance pos_ past the prefix and the message.
// On a truncated tail return false and leave pos_ where it is.
bool Parser::next(Msg& out) noexcept {
    return false;
}

}  // namespace ob::itch

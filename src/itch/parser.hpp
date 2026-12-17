#pragma once
#include <cstddef>
#include <span>

#include "itch/messages.hpp"

namespace ob::itch {

// Decodes one message. `p` points at the type byte; `len` is the value of its length prefix.
// Messages the book doesn't use (trades, NOII, ...) only need type, locate and ts filled in.
// An unknown type byte is kept as-is in `type`.
// Precondition: `len` bytes are readable at `p`.
[[nodiscard]] Msg decode(const std::byte* p, std::size_t len) noexcept;

// Walks a buffer of length-prefixed messages:  [u16 len][len bytes][u16 len][len bytes]...
// Doesn't own the buffer (usually it's a MappedFile's bytes()).
class Parser {
public:
    explicit Parser(std::span<const std::byte> buf) noexcept : buf_(buf) {}

    // Decodes the next message into `out` and returns true. Returns false, without moving,
    // at the end of the buffer or if the rest is too short for the next message (truncated).
    [[nodiscard]] bool next(Msg& out) noexcept;

    [[nodiscard]] std::size_t offset() const noexcept { return pos_; }
    [[nodiscard]] std::size_t size() const noexcept { return buf_.size(); }

private:
    std::span<const std::byte> buf_;
    std::size_t pos_ = 0;
};

}  // namespace ob::itch

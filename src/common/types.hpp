#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>

namespace ob {

using Price = std::uint32_t;      // ITCH price: 4 implied decimals, so $150.35 == 1'503'500
using Qty = std::uint32_t;        // shares
using OrderId = std::uint64_t;    // ITCH order reference number, unique across the whole day
using Locate = std::uint16_t;     // ITCH stock locate code: use it as an array index per symbol
using Timestamp = std::uint64_t;  // nanoseconds since midnight

enum class Side : std::uint8_t { Buy, Sell };

[[nodiscard]] constexpr Side opposite(Side s) noexcept {
    return s == Side::Buy ? Side::Sell : Side::Buy;
}

// Fixed 64 rather than std::hardware_destructive_interference_size: GCC warns that the
// standard constant can change between compiler flags (an ABI hazard in headers). Some
// low-latency code uses 128 because Intel's adjacent-line prefetcher pulls lines in pairs.
// That's a good experiment for phase 6.
inline constexpr std::size_t kCacheLine = 64;

inline constexpr Locate kMaxLocate = std::numeric_limits<Locate>::max();

}  // namespace ob

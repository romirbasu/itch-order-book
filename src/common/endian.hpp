#pragma once
// Big-endian, unaligned loads and stores for the ITCH wire format.
//
// Why memcpy instead of *reinterpret_cast<const uint32_t*>(p)?
//  - ITCH fields are not aligned, and a misaligned load through a typed pointer is UB.
//  - Reading bytes through a uint32_t* breaks strict aliasing, also UB.
// A fixed-size memcpy compiles to one mov (plus bswap, or a single movbe), so it is free.
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace ob::be {

template <typename T>
[[nodiscard]] inline T load(const std::byte* p) noexcept {
    static_assert(std::is_unsigned_v<T>);
    T v;
    std::memcpy(&v, p, sizeof(T));
    if constexpr (std::endian::native == std::endian::little && sizeof(T) > 1) {
        v = std::byteswap(v);
    }
    return v;
}

template <typename T>
inline void store(std::byte* p, T v) noexcept {
    static_assert(std::is_unsigned_v<T>);
    if constexpr (std::endian::native == std::endian::little && sizeof(T) > 1) {
        v = std::byteswap(v);
    }
    std::memcpy(p, &v, sizeof(T));
}

[[nodiscard]] inline std::uint16_t u16(const std::byte* p) noexcept {
    return load<std::uint16_t>(p);
}
[[nodiscard]] inline std::uint32_t u32(const std::byte* p) noexcept {
    return load<std::uint32_t>(p);
}
[[nodiscard]] inline std::uint64_t u64(const std::byte* p) noexcept {
    return load<std::uint64_t>(p);
}

// ITCH timestamps are 6 bytes: nanoseconds since midnight.
[[nodiscard]] inline std::uint64_t u48(const std::byte* p) noexcept {
    return (std::uint64_t{u16(p)} << 32) | std::uint64_t{u32(p + 2)};
}
inline void store48(std::byte* p, std::uint64_t v) noexcept {
    store<std::uint16_t>(p, static_cast<std::uint16_t>(v >> 32));
    store<std::uint32_t>(p + 2, static_cast<std::uint32_t>(v));
}

}  // namespace ob::be

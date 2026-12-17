#pragma once
// Timing and CPU pinning: the two platform-specific things the benchmarks need.
#include <chrono>
#include <cstdint>

#if defined(_MSC_VER)
#include <intrin.h>
#elif defined(__x86_64__) || defined(__i386__)
#include <x86intrin.h>
#endif

namespace ob {

// Raw CPU timestamp counter: about 20 cycles to read, versus ~20-50 ns for steady_clock.
// Modern x86 CPUs have an invariant TSC that ticks at a constant rate and is synchronised
// across cores, so stamps taken on the producer and consumer cores can be subtracted.
// (Check `grep constant_tsc /proc/cpuinfo` on Linux.)
[[nodiscard]] inline std::uint64_t rdtsc() noexcept {
#if defined(_MSC_VER) || defined(__x86_64__) || defined(__i386__)
    return __rdtsc();
#else
    return static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
#endif
}

// Converts TSC ticks to nanoseconds. Call calibrate() once at startup, before measuring.
class TscClock {
public:
    static void calibrate(int milliseconds = 200);
    [[nodiscard]] static double ns_per_tick() noexcept;
    [[nodiscard]] static std::uint64_t to_ns(std::uint64_t ticks) noexcept;
};

// Pins the calling thread to one logical CPU. Returns false if the OS refused (or on macOS,
// which has no hard affinity). Pick two physical cores that share an L3 cache, and avoid a
// core's hyperthread sibling.
bool pin_current_thread(int cpu) noexcept;

}  // namespace ob

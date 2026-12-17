#pragma once
#include <atomic>
#include <cstddef>
#include <type_traits>

#include "common/types.hpp"

namespace ob {

// Bounded, lock-free, single-producer / single-consumer ring buffer.
//
// Exactly one thread calls try_push and exactly one other thread calls try_pop.
// head_ and tail_ are counters that only ever increase; the slot is counter & (N - 1).
//   empty: head_ == tail_          full: tail_ - head_ == N
//
// Each side also keeps a plain (non-atomic) cached copy of the other side's counter, and only
// re-reads the real atomic when the cached value says empty/full. That keeps cache-line
// traffic between the two cores rare.
//
// Padded = false packs both sides into the same cache line. Keep it: bench/bench_queue.cpp
// runs both, so you can show false sharing in numbers.
//
// The object embeds the whole buffer, so it's big: create it with std::make_unique.
template <typename T, std::size_t N, bool Padded = true>
class SpscQueue {
    static_assert(N >= 2 && (N & (N - 1)) == 0, "N must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>, "keep queue elements trivially copyable");
    static constexpr std::size_t kAlign = Padded ? kCacheLine : alignof(std::size_t);

public:
    [[nodiscard]] static constexpr std::size_t capacity() noexcept { return N; }

    // Producer thread only. Returns false if the queue is full.
    bool try_push(const T& value) noexcept {
        const std::size_t t = tail_.load(std::memory_order_relaxed);
        if (t - cached_head_ == N) {
            cached_head_ = head_.load(std::memory_order_acquire);
            if (t - cached_head_ == N) return false;
        }
        buf_[t & kMask] = value;
        tail_.store(t + 1, std::memory_order_release);
        return true;
    }
    // Consumer thread only. Returns false if the queue is empty.
    bool try_pop(T& out) noexcept {
        const std::size_t h = head_.load(std::memory_order_relaxed);
        if (h == cached_tail_) {
            cached_tail_ = tail_.load(std::memory_order_acquire);
            if (h == cached_tail_) return false;
        }
        out = buf_[h & kMask];
        head_.store(h + 1, std::memory_order_release);
        return true;
    }
private:
    static constexpr std::size_t kMask = N - 1;

    // Consumer-owned cache line.
    alignas(kAlign) std::atomic<std::size_t> head_{0};  // next slot to read
    std::size_t cached_tail_{0};                        // consumer's last view of tail_

    // Producer-owned cache line.
    alignas(kAlign) std::atomic<std::size_t> tail_{0};  // next slot to write
    std::size_t cached_head_{0};                        // producer's last view of head_

    alignas(kAlign) T buf_[N];
};

}  // namespace ob

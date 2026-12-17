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
// Memory ordering: the producer writes the slot, then publishes it with a release store to
// tail_. The consumer's acquire load of tail_ synchronises with that store, so once it sees the
// new tail, the slot's contents are guaranteed visible. The same pairing runs the other way
// (release on head_, acquire by the producer) so the producer never overwrites a slot the
// consumer is still reading. Each thread loads its *own* counter relaxed: no other thread
// writes it, so there is nothing to synchronise with.
//
// Two knobs, both kept so bench/bench_queue.cpp can measure them:
//  - Padded: put the consumer's and producer's data on separate cache lines. Without it, every
//    write by one core invalidates the line the other core is reading (false sharing).
//  - CacheIndices: each side keeps a plain copy of the other side's counter and only re-reads
//    the shared atomic when the copy says empty/full. Most operations then touch no shared
//    line at all.
//
// The object embeds the whole buffer, so it's big: create it with std::make_unique.
template <typename T, std::size_t N, bool Padded = true, bool CacheIndices = true>
class SpscQueue {
    static_assert(N >= 2 && (N & (N - 1)) == 0, "N must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>, "keep queue elements trivially copyable");
    static constexpr std::size_t kAlign = Padded ? kCacheLine : alignof(std::size_t);

public:
    [[nodiscard]] static constexpr std::size_t capacity() noexcept { return N; }

    // Producer thread only. Returns false if the queue is full.
    bool try_push(const T& value) noexcept {
        const std::size_t t = tail_.load(std::memory_order_relaxed);
        if constexpr (CacheIndices) {
            if (t - cached_head_ == N) {
                cached_head_ = head_.load(std::memory_order_acquire);
                if (t - cached_head_ == N) return false;
            }
        } else {
            if (t - head_.load(std::memory_order_acquire) == N) return false;
        }
        buf_[t & kMask] = value;
        tail_.store(t + 1, std::memory_order_release);
        return true;
    }

    // Consumer thread only. Returns false if the queue is empty.
    bool try_pop(T& out) noexcept {
        const std::size_t h = head_.load(std::memory_order_relaxed);
        if constexpr (CacheIndices) {
            if (h == cached_tail_) {
                cached_tail_ = tail_.load(std::memory_order_acquire);
                if (h == cached_tail_) return false;
            }
        } else {
            if (h == tail_.load(std::memory_order_acquire)) return false;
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

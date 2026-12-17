#pragma once
#include <cstddef>
#include <memory>
#include <vector>

namespace ob {

// Fixed-size object pool: objects live in chunks of ChunkSize that are never moved or freed
// until the pool dies, so pointers stay valid. Freed objects go on a stack and are reused
// LIFO, which hands back the most recently used (still cache-hot) memory first.
//
// After warm-up, allocate() and release() never touch the heap. The free stack is reserved to
// the pool's full capacity in grow(), so release()'s push_back can never reallocate.
template <typename T, std::size_t ChunkSize = 4096>
class SlabPool {
public:
    explicit SlabPool(std::size_t reserve = 0) {
        while (capacity_ < reserve) grow();
    }

    SlabPool(const SlabPool&) = delete;
    SlabPool& operator=(const SlabPool&) = delete;

    // Returns a value-initialised T. Grows by one chunk when empty (throws std::bad_alloc on
    // out-of-memory, like new).
    [[nodiscard]] T* allocate() {
        if (free_.empty()) grow();
        T* p = free_.back();
        free_.pop_back();
        *p = T{};
        ++live_;
        return p;
    }

    void release(T* p) noexcept {
        free_.push_back(p);
        --live_;
    }

    // Objects handed out and not yet released. Tests use this to catch leaks.
    [[nodiscard]] std::size_t live() const noexcept { return live_; }
    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }

private:
    void grow() {
        auto chunk = std::make_unique<T[]>(ChunkSize);
        capacity_ += ChunkSize;
        free_.reserve(capacity_);
        // Push in reverse so consecutive allocations walk forward through memory.
        for (std::size_t i = ChunkSize; i-- > 0;) free_.push_back(&chunk[i]);
        chunks_.push_back(std::move(chunk));
    }

    std::vector<std::unique_ptr<T[]>> chunks_;
    std::vector<T*> free_;
    std::size_t capacity_ = 0;
    std::size_t live_ = 0;
};

}  // namespace ob

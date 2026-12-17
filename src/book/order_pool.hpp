#pragma once
#include <cstddef>

#include "book/order.hpp"

namespace ob {

// Owns every Order. Books borrow pointers from it and give them back on removal.
//
// Phase 2: implement with plain new/delete, so correctness comes first.
// Phase 6: switch to a pre-allocated slab (one big array, or fixed-size chunks so addresses
// stay stable) plus an intrusive free list, so the hot path never calls malloc. Benchmark
// before and after.
class OrderPool {
public:
    explicit OrderPool(std::size_t reserve = 0);
    ~OrderPool();

    OrderPool(const OrderPool&) = delete;
    OrderPool& operator=(const OrderPool&) = delete;

    // Returns a value-initialised Order, or nullptr if out of capacity.
    [[nodiscard]] Order* allocate();
    void release(Order* o) noexcept;

    // Orders allocated and not yet released. Tests use this to catch leaks.
    [[nodiscard]] std::size_t live() const noexcept { return live_; }

private:
    std::size_t live_ = 0;
    // TODO(phase 2, then phase 6): storage.
};

}  // namespace ob

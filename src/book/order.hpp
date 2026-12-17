#pragma once
#include <cstdint>

#include "common/types.hpp"

namespace ob {

struct PriceLevel;

// A resting order. Owned by an OrderPool; books and indexes only hold non-owning pointers.
// prev/next form an intrusive FIFO list inside the order's price level: cancels are O(1)
// with no search, and there's no separate list-node allocation.
struct Order {
    OrderId id{};
    Order* prev{};
    Order* next{};
    PriceLevel* level{};  // back-pointer, so execute/cancel reach the level without a lookup
    Price price{};
    Qty qty{};  // remaining
    Side side{};
    // TODO(phase 6): print sizeof(Order). Put the fields touched on every match first and
    // keep the struct within one cache line.
};

// All resting orders at one price on one side, oldest first.
//
// Order::level points into whatever container holds the levels. std::map nodes never move,
// so that's safe in phase 2. If phase 6 moves levels into a std::vector, the pointers break
// on reallocation: store an index instead, or reserve up front.
struct PriceLevel {
    Price price{};
    Qty total_qty{};
    std::uint32_t count{};
    Order* head{};  // oldest: trades first (time priority)
    Order* tail{};  // newest

    // TODO(phase 2): link `o` at the tail, set o->level, update total_qty and count.
    void push_back(Order* o) noexcept;
    // TODO(phase 2): unlink `o` from anywhere in the list and update total_qty and count.
    void erase(Order* o) noexcept;

    [[nodiscard]] bool empty() const noexcept { return head == nullptr; }
};

}  // namespace ob

#pragma once
#include <cstdint>

#include "common/types.hpp"

namespace ob {

struct PriceLevel;

// A resting order. Owned by an OrderPool; books and indexes only hold non-owning pointers.
// prev/next form an intrusive FIFO list inside the order's price level: cancels are O(1)
// with no search, and there's no separate list-node allocation.
//
// 48 bytes (41 of fields plus padding), so it never straddles more than two cache lines and
// the pointers walked during matching (next, level) sit next to the id.
struct Order {
    OrderId id{};
    Order* prev{};
    Order* next{};
    PriceLevel* level{};  // back-pointer, so execute/cancel reach the level without a lookup
    Price price{};
    Qty qty{};  // remaining
    Side side{};
};
static_assert(sizeof(Order) <= 48);

// All resting orders at one price on one side, oldest first. Levels come from a slab pool
// (see OrderBook), so Order::level stays valid while the book's sorted ladder shifts around.
struct PriceLevel {
    Price price{};
    Qty total_qty{};
    std::uint32_t count{};
    Order* head{};  // oldest: trades first (time priority)
    Order* tail{};  // newest

    // Link `o` at the tail and set o->level.
    void push_back(Order* o) noexcept;
    // Unlink `o` from anywhere in the list.
    void erase(Order* o) noexcept;

    [[nodiscard]] bool empty() const noexcept { return head == nullptr; }
};

}  // namespace ob

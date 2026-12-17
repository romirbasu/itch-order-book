#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "book/order.hpp"
#include "book/order_index.hpp"
#include "book/order_pool.hpp"

namespace ob {

// A price level as seen from outside the book.
struct LevelView {
    Price price;
    Qty qty;
    std::uint32_t orders;
    bool operator==(const LevelView&) const = default;
};

// Limit order book for one symbol, with price-time priority: best price first, then oldest.
// Used both by the ITCH BookBuilder (passive add/execute/cancel) and by the MatchingEngine.
// The book itself never matches; it just keeps resting orders in priority order.
class OrderBook {
public:
    explicit OrderBook(OrderPool& pool) noexcept : pool_(&pool) {}
    ~OrderBook();  // returns every resting order to the pool

    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;

    // Each returns false and changes nothing if the order id is unknown.
    // add also fails if the id is already resting, or qty == 0.
    bool add(OrderId id, Side side, Price price, Qty qty);
    // Reduce by qty; remove once nothing is left. qty > remaining is a data error: false.
    bool execute(OrderId id, Qty qty);
    // Partial cancel; cancelling >= the remaining qty removes the order.
    bool cancel(OrderId id, Qty qty);
    // Delete the whole order.
    bool remove(OrderId id);
    // Remove old_id, then add new_id (same side) at the back of its level: loses priority.
    // Fails if old_id is unknown or new_id is already resting.
    bool replace(OrderId old_id, OrderId new_id, Price price, Qty qty);

    [[nodiscard]] std::optional<LevelView> best_bid() const;
    [[nodiscard]] std::optional<LevelView> best_ask() const;
    // Up to n levels, best first: bids high to low, asks low to high.
    [[nodiscard]] std::vector<LevelView> depth(Side side, std::size_t n = SIZE_MAX) const;
    // Oldest order at the best price on `side`, or nullptr. The engine matches against it.
    [[nodiscard]] const Order* front(Side side) const;
    [[nodiscard]] const Order* find(OrderId id) const;
    [[nodiscard]] std::size_t order_count() const noexcept { return orders_.size(); }

    // True if best bid >= best ask. The matching engine's book must never be crossed. For an
    // ITCH-built book a crossed state means a bug (or a message you're not handling).
    [[nodiscard]] bool crossed() const {
        const auto b = best_bid();
        const auto a = best_ask();
        return b && a && b->price >= a->price;
    }

    // Empty string if the book is consistent, else a description of the first problem:
    // each level's total_qty/count match its orders, no empty levels are kept, prev/next links
    // agree, every order's level/side/price match where it sits, and orders_ matches the
    // levels exactly. Slow; for tests and debug runs.
    [[nodiscard]] std::string check_invariants() const;

private:
    // One side of the book: levels sorted by `key`, with the BEST level at the back.
    //   bids: key = price            (ascending, so the highest bid is last)
    //   asks: key = ~price           (bit-flipped, so the lowest ask is last)
    // One code path then serves both sides. Most activity is at or near the best price, so
    // inserts and erases there move only a few elements, and the search starts from the back.
    // The vector holds small {key, PriceLevel*} pairs, many per cache line, instead of a tree
    // of separately allocated nodes. PriceLevel objects themselves live in a slab pool, so
    // Order::level pointers stay valid when the vector shifts.
    struct LevelRef {
        std::uint32_t key;
        PriceLevel* level;
    };
    using Ladder = std::vector<LevelRef>;

    static std::uint32_t key_of(Side side, Price price) noexcept {
        return side == Side::Buy ? price : ~price;
    }
    Ladder& ladder(Side side) noexcept { return side == Side::Buy ? bids_ : asks_; }
    const Ladder& ladder(Side side) const noexcept { return side == Side::Buy ? bids_ : asks_; }

    // Index of the first entry with key >= `key` (std::lower_bound semantics), checking the
    // last few entries linearly before falling back to binary search.
    static std::size_t lower_bound(const Ladder& l, std::uint32_t key) noexcept;
    PriceLevel* find_or_insert_level(Side side, Price price);
    void unlink(Order* o);

    OrderPool* pool_;  // non-owning; the pool must outlive the book
    SlabPool<PriceLevel, 64> level_pool_;  // small chunks: thousands of books
    Ladder bids_;
    Ladder asks_;
    OrderIndex orders_;
};

}  // namespace ob

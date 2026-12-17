#pragma once
#include <cstdint>
#include <vector>

#include "book/order_book.hpp"
#include "book/order_pool.hpp"

namespace ob {

enum class OrderType : std::uint8_t { Limit, Market };

struct NewOrder {
    OrderId id{};
    Side side{};
    OrderType type{OrderType::Limit};
    Price price{};  // ignored for market orders
    Qty qty{};
};

struct Trade {
    OrderId taker{};
    OrderId maker{};
    Price price{};  // always the resting (maker) order's price
    Qty qty{};
    Side taker_side{};
    bool operator==(const Trade&) const = default;
};

// Single-symbol matching engine with price-time priority.
//
// Rules (tests/test_matching_engine.cpp pins each one down):
//  - An incoming order trades against the other side while it crosses: a buy crosses if its
//    price >= best ask, a sell if its price <= best bid. Market orders cross at any price.
//  - Each fill is at the maker's price, oldest maker first within a level.
//  - A limit order's unfilled remainder rests. A market order's remainder is dropped.
//  - Trades are appended to `trades`. The caller owns and reuses the vector, so once it has
//    grown there is no allocation on the hot path.
class MatchingEngine {
public:
    explicit MatchingEngine(std::size_t order_reserve = 0);

    // Returns the quantity left resting (0 if fully filled, or for market orders).
    // Does nothing and returns 0 if qty == 0 or the id is already resting.
    Qty submit(const NewOrder& order, std::vector<Trade>& trades);

    // Returns false if the id isn't resting.
    bool cancel(OrderId id);

    // Returns false if the id isn't resting. Otherwise:
    //  - new_qty == 0: cancel.
    //  - same price and new_qty <= current qty: shrink in place, keeping time priority.
    //  - anything else (new price, or more qty): cancel, then submit as a new limit order with
    //    the same id and side. It loses priority and may trade immediately.
    bool modify(OrderId id, Price new_price, Qty new_qty, std::vector<Trade>& trades);

    [[nodiscard]] const OrderBook& book() const noexcept { return book_; }

private:
    OrderPool pool_;  // declared before book_, so it's destroyed after book_
    OrderBook book_;
};

}  // namespace ob

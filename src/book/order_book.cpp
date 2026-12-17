#include "book/order_book.hpp"

namespace ob {

// Suggestion: one private helper, e.g. `void unlink(Order* o)`, that takes an order out of
// its level (dropping the level if it empties), out of orders_, and back to the pool.
// execute, cancel, remove and replace can all share it.

// TODO(phase 2): release every resting order to pool_.
OrderBook::~OrderBook() {}

// TODO(phase 2): reject duplicates and qty == 0, allocate from pool_, find or create the
// level on the right side, push_back, index by id.
bool OrderBook::add(OrderId id, Side side, Price price, Qty qty) { return false; }

// TODO(phase 2): reduce the order and its level's total; remove the order at zero.
bool OrderBook::execute(OrderId id, Qty qty) { return false; }

// TODO(phase 2)
bool OrderBook::cancel(OrderId id, Qty qty) { return false; }

// TODO(phase 2)
bool OrderBook::remove(OrderId id) { return false; }

// TODO(phase 2): validate both ids before changing anything.
bool OrderBook::replace(OrderId old_id, OrderId new_id, Price price, Qty qty) { return false; }

// TODO(phase 2)
std::optional<LevelView> OrderBook::best_bid() const { return std::nullopt; }

// TODO(phase 2)
std::optional<LevelView> OrderBook::best_ask() const { return std::nullopt; }

// TODO(phase 2)
std::vector<LevelView> OrderBook::depth(Side side, std::size_t n) const { return {}; }

// TODO(phase 2)
const Order* OrderBook::front(Side side) const { return nullptr; }

// TODO(phase 2)
const Order* OrderBook::find(OrderId id) const { return nullptr; }

// TODO(phase 2): return "" once everything checks out.
std::string OrderBook::check_invariants() const {
    return "check_invariants() not implemented yet (phase 2)";
}

}  // namespace ob

#include "engine/matching_engine.hpp"

namespace ob {

MatchingEngine::MatchingEngine(std::size_t order_reserve)
    : pool_(order_reserve), book_(pool_) {}

// TODO(phase 3): reject qty == 0 and duplicate ids. Then, while qty remains and the order
// crosses book_.front(opposite(side)): fill min(qty, maker qty) at the maker's price, append
// a Trade, and book_.execute(maker id, fill). Finally rest the remainder (limit) or drop it
// (market).
Qty MatchingEngine::submit(const NewOrder& order, std::vector<Trade>& trades) { return 0; }

// TODO(phase 3)
bool MatchingEngine::cancel(OrderId id) { return false; }

// TODO(phase 3): the shrink-in-place case is book_.cancel(id, current - new_qty).
bool MatchingEngine::modify(OrderId id, Price new_price, Qty new_qty,
                            std::vector<Trade>& trades) {
    return false;
}

}  // namespace ob

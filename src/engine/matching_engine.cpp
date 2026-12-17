#include "engine/matching_engine.hpp"

#include <algorithm>

namespace ob {

MatchingEngine::MatchingEngine(std::size_t order_reserve)
    : pool_(order_reserve), book_(pool_) {}

Qty MatchingEngine::submit(const NewOrder& o, std::vector<Trade>& trades) {
    if (o.qty == 0 || book_.find(o.id)) return 0;
    Qty left = o.qty;
    const Side opp = opposite(o.side);
    while (left > 0) {
        const Order* m = book_.front(opp);
        if (!m) break;
        if (o.type == OrderType::Limit &&
            (o.side == Side::Buy ? m->price > o.price : m->price < o.price))
            break;
        const Qty f = std::min(left, m->qty);
        trades.push_back({o.id, m->id, m->price, f, o.side});
        book_.execute(m->id, f);
        left -= f;
    }
    if (o.type == OrderType::Market || left == 0) return 0;
    book_.add(o.id, o.side, o.price, left);
    return left;
}

bool MatchingEngine::cancel(OrderId id) { return book_.remove(id); }

bool MatchingEngine::modify(OrderId id, Price new_price, Qty new_qty,
                            std::vector<Trade>& trades) {
    const Order* o = book_.find(id);
    if (!o) return false;
    if (new_qty == 0) return book_.remove(id);
    if (new_price == o->price && new_qty <= o->qty) {
        if (new_qty < o->qty) book_.cancel(id, o->qty - new_qty);
        return true;
    }
    const Side s = o->side;
    book_.remove(id);
    submit({id, s, OrderType::Limit, new_price, new_qty}, trades);
    return true;
}

}  // namespace ob

#include "book/order_book.hpp"

namespace ob {

namespace {
LevelView view(const PriceLevel& l) { return {l.price, l.total_qty, l.count}; }
}  // namespace

OrderBook::~OrderBook() {
    for (auto& [id, o] : orders_) pool_->release(o);
}

void OrderBook::unlink(Order* o) {
    PriceLevel* l = o->level;
    l->erase(o);
    if (l->empty()) {
        if (o->side == Side::Buy) bids_.erase(o->price); else asks_.erase(o->price);
    }
    orders_.erase(o->id);
    pool_->release(o);
}

bool OrderBook::add(OrderId id, Side side, Price price, Qty qty) {
    if (qty == 0 || orders_.contains(id)) return false;
    Order* o = pool_->allocate();
    if (!o) return false;
    o->id = id;
    o->side = side;
    o->price = price;
    o->qty = qty;
    PriceLevel* lvl;
    if (side == Side::Buy) {
        lvl = &bids_.try_emplace(price).first->second;
    } else {
        lvl = &asks_.try_emplace(price).first->second;
    }
    lvl->price = price;
    lvl->push_back(o);
    orders_.emplace(id, o);
    return true;
}

bool OrderBook::execute(OrderId id, Qty qty) {
    auto it = orders_.find(id);
    if (it == orders_.end()) return false;
    Order* o = it->second;
    if (qty > o->qty) return false;
    if (qty == o->qty) {
        unlink(o);
    } else {
        o->qty -= qty;
        o->level->total_qty -= qty;
    }
    return true;
}

bool OrderBook::cancel(OrderId id, Qty qty) {
    auto it = orders_.find(id);
    if (it == orders_.end()) return false;
    Order* o = it->second;
    if (qty >= o->qty) {
        unlink(o);
    } else {
        o->qty -= qty;
        o->level->total_qty -= qty;
    }
    return true;
}

bool OrderBook::remove(OrderId id) {
    auto it = orders_.find(id);
    if (it == orders_.end()) return false;
    unlink(it->second);
    return true;
}

bool OrderBook::replace(OrderId old_id, OrderId new_id, Price price, Qty qty) {
    auto it = orders_.find(old_id);
    if (it == orders_.end() || orders_.contains(new_id) || qty == 0) return false;
    const Side side = it->second->side;
    unlink(it->second);
    return add(new_id, side, price, qty);
}

std::optional<LevelView> OrderBook::best_bid() const {
    if (bids_.empty()) return std::nullopt;
    return view(bids_.begin()->second);
}

std::optional<LevelView> OrderBook::best_ask() const {
    if (asks_.empty()) return std::nullopt;
    return view(asks_.begin()->second);
}

std::vector<LevelView> OrderBook::depth(Side side, std::size_t n) const {
    std::vector<LevelView> out;
    const auto take = [&](const auto& m) {
        for (const auto& [p, l] : m) {
            if (out.size() >= n) break;
            out.push_back(view(l));
        }
    };
    if (side == Side::Buy) take(bids_); else take(asks_);
    return out;
}

const Order* OrderBook::front(Side side) const {
    if (side == Side::Buy) return bids_.empty() ? nullptr : bids_.begin()->second.head;
    return asks_.empty() ? nullptr : asks_.begin()->second.head;
}

const Order* OrderBook::find(OrderId id) const {
    auto it = orders_.find(id);
    return it == orders_.end() ? nullptr : it->second;
}

std::string OrderBook::check_invariants() const {
    std::size_t seen = 0;
    const auto check = [&](const auto& m, Side side) -> std::string {
        for (const auto& [p, l] : m) {
            if (l.price != p) return "level price mismatch";
            if (l.empty()) return "empty level kept";
            Qty total = 0;
            std::uint32_t count = 0;
            const Order* prev = nullptr;
            for (const Order* o = l.head; o; o = o->next) {
                if (o->prev != prev) return "bad prev link";
                if (o->level != &l) return "bad level pointer";
                if (o->side != side || o->price != p) return "order in wrong level";
                auto it = orders_.find(o->id);
                if (it == orders_.end() || it->second != o) return "index mismatch";
                total += o->qty;
                ++count;
                prev = o;
            }
            if (prev != l.tail) return "bad tail";
            if (total != l.total_qty || count != l.count) return "level totals wrong";
            seen += count;
        }
        return "";
    };
    if (auto s = check(bids_, Side::Buy); !s.empty()) return s;
    if (auto s = check(asks_, Side::Sell); !s.empty()) return s;
    if (seen != orders_.size()) return "index has extra orders";
    return "";
}

}  // namespace ob

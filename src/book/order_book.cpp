#include "book/order_book.hpp"

#include <algorithm>

namespace ob {

namespace {

LevelView view(const PriceLevel& l) { return {l.price, l.total_qty, l.count}; }

// How many levels to check linearly from the best end before binary searching. Almost all
// ITCH activity lands within a handful of levels of the best price.
constexpr std::size_t kLinearScan = 8;

}  // namespace

OrderBook::~OrderBook() {
    orders_.for_each([&](OrderId, Order* o) { pool_->release(o); });
}

std::size_t OrderBook::lower_bound(const Ladder& l, std::uint32_t key) noexcept {
    std::size_t i = l.size();
    const std::size_t stop = l.size() > kLinearScan ? l.size() - kLinearScan : 0;
    while (i > stop && l[i - 1].key >= key) --i;
    if (i > stop || stop == 0) return i;
    // Everything in [stop, size) is >= key, so the answer is in the prefix.
    const auto it = std::lower_bound(l.begin(), l.begin() + static_cast<std::ptrdiff_t>(stop), key,
                                     [](const LevelRef& r, std::uint32_t k) { return r.key < k; });
    return static_cast<std::size_t>(it - l.begin());
}

PriceLevel* OrderBook::find_or_insert_level(Side side, Price price) {
    Ladder& l = ladder(side);
    const std::uint32_t key = key_of(side, price);
    const std::size_t i = lower_bound(l, key);
    if (i < l.size() && l[i].key == key) return l[i].level;
    PriceLevel* lvl = level_pool_.allocate();
    lvl->price = price;
    l.insert(l.begin() + static_cast<std::ptrdiff_t>(i), LevelRef{key, lvl});
    return lvl;
}

// Takes an order out of its level (dropping the level if it empties), out of the index, and
// back to the pool. Every removal path ends here.
void OrderBook::unlink(Order* o) {
    PriceLevel* lvl = o->level;
    lvl->erase(o);
    if (lvl->empty()) {
        Ladder& l = ladder(o->side);
        const std::size_t i = lower_bound(l, key_of(o->side, o->price));
        l.erase(l.begin() + static_cast<std::ptrdiff_t>(i));
        level_pool_.release(lvl);
    }
    orders_.erase(o->id);
    pool_->release(o);
}

bool OrderBook::add(OrderId id, Side side, Price price, Qty qty) {
    if (qty == 0 || id == OrderIndex::kEmpty || orders_.find(id)) return false;
    Order* o = pool_->allocate();
    o->id = id;
    o->side = side;
    o->price = price;
    o->qty = qty;
    find_or_insert_level(side, price)->push_back(o);
    orders_.insert(id, o);
    return true;
}

bool OrderBook::execute(OrderId id, Qty qty) {
    Order* o = orders_.find(id);
    if (!o || qty > o->qty) return false;
    if (qty == o->qty) {
        unlink(o);
    } else {
        o->qty -= qty;
        o->level->total_qty -= qty;
    }
    return true;
}

bool OrderBook::cancel(OrderId id, Qty qty) {
    Order* o = orders_.find(id);
    if (!o) return false;
    if (qty >= o->qty) {
        unlink(o);
    } else {
        o->qty -= qty;
        o->level->total_qty -= qty;
    }
    return true;
}

bool OrderBook::remove(OrderId id) {
    Order* o = orders_.find(id);
    if (!o) return false;
    unlink(o);
    return true;
}

bool OrderBook::replace(OrderId old_id, OrderId new_id, Price price, Qty qty) {
    Order* o = orders_.find(old_id);
    if (!o || qty == 0 || new_id == OrderIndex::kEmpty || orders_.find(new_id)) return false;
    const Side side = o->side;
    unlink(o);
    return add(new_id, side, price, qty);
}

std::optional<LevelView> OrderBook::best_bid() const {
    if (bids_.empty()) return std::nullopt;
    return view(*bids_.back().level);
}

std::optional<LevelView> OrderBook::best_ask() const {
    if (asks_.empty()) return std::nullopt;
    return view(*asks_.back().level);
}

std::vector<LevelView> OrderBook::depth(Side side, std::size_t n) const {
    const Ladder& l = ladder(side);
    std::vector<LevelView> out;
    out.reserve(std::min(n, l.size()));
    for (auto it = l.rbegin(); it != l.rend() && out.size() < n; ++it) {
        out.push_back(view(*it->level));
    }
    return out;
}

const Order* OrderBook::front(Side side) const {
    const Ladder& l = ladder(side);
    return l.empty() ? nullptr : l.back().level->head;
}

const Order* OrderBook::find(OrderId id) const { return orders_.find(id); }

std::string OrderBook::check_invariants() const {
    std::size_t seen = 0;
    const auto check = [&](const Ladder& lad, Side side) -> std::string {
        for (std::size_t i = 0; i < lad.size(); ++i) {
            const LevelRef& ref = lad[i];
            const PriceLevel& l = *ref.level;
            if (i > 0 && lad[i - 1].key >= ref.key) return "ladder not strictly sorted";
            if (key_of(side, l.price) != ref.key) return "level price does not match its key";
            if (l.empty()) return "empty level kept";
            Qty total = 0;
            std::uint32_t count = 0;
            const Order* prev = nullptr;
            for (const Order* o = l.head; o; o = o->next) {
                if (o->prev != prev) return "bad prev link";
                if (o->level != &l) return "bad level pointer";
                if (o->side != side || o->price != l.price) return "order in wrong level";
                if (orders_.find(o->id) != o) return "index mismatch";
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
    if (seen != orders_.size()) return "index has orders that aren't in any level";
    if (level_pool_.live() != bids_.size() + asks_.size()) return "price levels leaked";
    return "";
}

}  // namespace ob

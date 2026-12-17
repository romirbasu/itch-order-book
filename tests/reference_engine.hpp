#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <vector>

#include "book/order_book.hpp"
#include "engine/matching_engine.hpp"

namespace ob::test {

class ReferenceEngine {
public:
    Qty submit(const NewOrder& o, std::vector<Trade>& trades) {
        if (o.qty == 0 || locate(o.id).first) return 0;
        auto& opp = o.side == Side::Buy ? asks_ : bids_;
        const bool opp_is_ask = o.side == Side::Buy;
        Qty left = o.qty;
        while (left > 0 && !opp.empty()) {
            std::size_t best = 0;
            for (std::size_t i = 1; i < opp.size(); ++i) {
                const auto& a = opp[i];
                const auto& b = opp[best];
                const bool better = opp_is_ask ? (a.price < b.price || (a.price == b.price && a.seq < b.seq))
                                               : (a.price > b.price || (a.price == b.price && a.seq < b.seq));
                if (better) best = i;
            }
            auto& m = opp[best];
            const bool crosses = o.type == OrderType::Market ||
                                 (o.side == Side::Buy ? m.price <= o.price : m.price >= o.price);
            if (!crosses) break;
            const Qty f = std::min(left, m.qty);
            trades.push_back({o.id, m.id, m.price, f, o.side});
            m.qty -= f;
            left -= f;
            if (m.qty == 0) opp.erase(opp.begin() + static_cast<std::ptrdiff_t>(best));
        }
        if (o.type == OrderType::Market || left == 0) return 0;
        (o.side == Side::Buy ? bids_ : asks_).push_back({o.id, o.price, left, next_seq_++});
        return left;
    }

    bool cancel(OrderId id) {
        auto [v, i] = locate(id);
        if (!v) return false;
        v->erase(v->begin() + static_cast<std::ptrdiff_t>(i));
        return true;
    }

    bool modify(OrderId id, Price new_price, Qty new_qty, std::vector<Trade>& trades) {
        auto [v, i] = locate(id);
        if (!v) return false;
        if (new_qty == 0) return cancel(id);
        Resting& r = (*v)[i];
        if (r.price == new_price && new_qty <= r.qty) {
            r.qty = new_qty;
            return true;
        }
        const Side s = v == &bids_ ? Side::Buy : Side::Sell;
        cancel(id);
        submit({id, s, OrderType::Limit, new_price, new_qty}, trades);
        return true;
    }

    [[nodiscard]] std::vector<LevelView> depth(Side side) const {
        std::map<Price, LevelView> agg;
        for (const auto& r : side == Side::Buy ? bids_ : asks_) {
            auto& l = agg.try_emplace(r.price, LevelView{r.price, 0, 0}).first->second;
            l.qty += r.qty;
            ++l.orders;
        }
        std::vector<LevelView> out;
        for (auto& [p, l] : agg) out.push_back(l);
        if (side == Side::Buy) std::reverse(out.begin(), out.end());
        return out;
    }

private:
    struct Resting {
        OrderId id;
        Price price;
        Qty qty;
        std::uint64_t seq;
    };
    std::pair<std::vector<Resting>*, std::size_t> locate(OrderId id) {
        for (auto* v : {&bids_, &asks_})
            for (std::size_t i = 0; i < v->size(); ++i)
                if ((*v)[i].id == id) return {v, i};
        return {nullptr, 0};
    }
    std::vector<Resting> bids_;
    std::vector<Resting> asks_;
    std::uint64_t next_seq_ = 0;
};

}  // namespace ob::test

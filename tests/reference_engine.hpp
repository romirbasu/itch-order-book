#pragma once
// A deliberately naive matching engine: one std::vector of resting orders per side, found by
// linear scan. Slow and obviously correct; test_engine_differential.cpp checks the real
// MatchingEngine against it on random order flow.
//
// TODO(phase 3): implement it, following the rules in engine/matching_engine.hpp exactly.
// Keep it as simple as you can: this is the oracle, and cleverness here defeats the point.
// Writing it before the real engine is a good way to pin the rules down.
#include <cstdint>
#include <vector>

#include "book/order_book.hpp"
#include "engine/matching_engine.hpp"

namespace ob::test {

class ReferenceEngine {
public:
    Qty submit(const NewOrder& order, std::vector<Trade>& trades) { return 0; }
    bool cancel(OrderId id) { return false; }
    bool modify(OrderId id, Price new_price, Qty new_qty, std::vector<Trade>& trades) {
        return false;
    }
    // Same shape as OrderBook::depth: aggregated levels, best first.
    [[nodiscard]] std::vector<LevelView> depth(Side side) const { return {}; }

private:
    struct Resting {
        OrderId id;
        Price price;
        Qty qty;
        std::uint64_t seq;  // arrival order, for time priority
    };
    std::vector<Resting> bids_;
    std::vector<Resting> asks_;
    std::uint64_t next_seq_ = 0;
};

}  // namespace ob::test

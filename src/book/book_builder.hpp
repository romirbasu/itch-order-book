#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "book/order_book.hpp"
#include "book/order_pool.hpp"
#include "itch/messages.hpp"

namespace ob {

// Rebuilds every symbol's book from the ITCH stream. No matching happens here: ITCH is the
// exchange's *output*, so fills arrive as E and C messages instead of being computed.
class BookBuilder {
public:
    struct Stats {
        std::uint64_t messages = 0;       // every message passed to apply()
        std::uint64_t book_updates = 0;   // A F E C X D U that the book accepted
        std::uint64_t unknown_order = 0;  // E C X D U for an order ref the book didn't have
    };

    explicit BookBuilder(std::size_t order_reserve = 0);

    void apply(const itch::Msg& m);

    // Book for a stock locate, or nullptr if no order for that locate has arrived yet.
    [[nodiscard]] const OrderBook* book(Locate locate) const;
    // Ticker from the Stock Directory ('R') message, trailing spaces stripped. Empty if unseen.
    [[nodiscard]] std::string_view symbol(Locate locate) const;
    // Linear search by ticker: fine for tools, not for the hot path.
    [[nodiscard]] std::optional<Locate> find_locate(std::string_view symbol) const;
    [[nodiscard]] const Stats& stats() const noexcept { return stats_; }

private:
    OrderBook& book_for(Locate locate);  // creates the book on first use

    // Declaration order is deliberate. Members are destroyed in reverse order, so books_ is
    // destroyed first and hands its orders back to pool_ while pool_ still exists.
    OrderPool pool_;
    std::vector<std::unique_ptr<OrderBook>> books_;  // indexed by locate
    std::vector<std::array<char, 8>> symbols_;       // indexed by locate
    Stats stats_;
};

}  // namespace ob

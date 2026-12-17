#include "book/book_builder.hpp"

namespace ob {

BookBuilder::BookBuilder(std::size_t order_reserve)
    : pool_(order_reserve),
      books_(std::size_t{kMaxLocate} + 1),
      symbols_(std::size_t{kMaxLocate} + 1) {}

// TODO(phase 2): count the message, then dispatch on m.type:
//   R     remember m.symbol for m.locate
//   A F   add            E C   execute       X   cancel
//   D     remove         U     replace
//   other ignore (just counted)
// For E C X D U, a false return from the book means the order ref is unknown: count it.
void BookBuilder::apply(const itch::Msg& m) {}

const OrderBook* BookBuilder::book(Locate locate) const { return books_[locate].get(); }

std::string_view BookBuilder::symbol(Locate locate) const {
    const auto& s = symbols_[locate];
    std::string_view v(s.data(), s.size());
    while (!v.empty() && (v.back() == ' ' || v.back() == '\0')) v.remove_suffix(1);
    return v;
}

std::optional<Locate> BookBuilder::find_locate(std::string_view sym) const {
    if (sym.empty()) return std::nullopt;
    for (std::size_t i = 0; i <= kMaxLocate; ++i) {
        if (symbol(static_cast<Locate>(i)) == sym) return static_cast<Locate>(i);
    }
    return std::nullopt;
}

OrderBook& BookBuilder::book_for(Locate locate) {
    auto& slot = books_[locate];
    if (!slot) slot = std::make_unique<OrderBook>(pool_);
    return *slot;
}

}  // namespace ob

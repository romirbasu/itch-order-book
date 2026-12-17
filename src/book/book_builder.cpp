#include "book/book_builder.hpp"

namespace ob {

BookBuilder::BookBuilder(std::size_t order_reserve)
    : pool_(order_reserve),
      books_(std::size_t{kMaxLocate} + 1),
      symbols_(std::size_t{kMaxLocate} + 1) {}

// Dispatch on type. For E C X D U a false return from the book means the order ref is
// unknown (e.g. the file starts mid-day), which is counted rather than treated as fatal.
// C executes at a different price than the order's limit, but the order itself still rests at
// its limit price, so it updates the book exactly like E.
void BookBuilder::apply(const itch::Msg& m) {
    ++stats_.messages;
    using T = itch::MsgType;
    bool ok = true;
    switch (m.type) {
        case T::StockDirectory:
            symbols_[m.locate] = m.symbol;
            return;
        case T::AddOrder:
        case T::AddOrderMpid:
            ok = book_for(m.locate).add(m.order_id, m.side, m.price, m.qty);
            break;
        case T::OrderExecuted:
        case T::OrderExecutedPrice:
            ok = book_for(m.locate).execute(m.order_id, m.qty);
            break;
        case T::OrderCancel:
            ok = book_for(m.locate).cancel(m.order_id, m.qty);
            break;
        case T::OrderDelete:
            ok = book_for(m.locate).remove(m.order_id);
            break;
        case T::OrderReplace:
            ok = book_for(m.locate).replace(m.order_id, m.new_order_id, m.price, m.qty);
            break;
        default:
            return;
    }
    if (ok) {
        ++stats_.book_updates;
    } else {
        ++stats_.unknown_order;
    }
}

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

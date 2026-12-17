#pragma once
// Pretty-printers so GoogleTest failure messages show values instead of raw bytes.
#include <ostream>

#include "book/order_book.hpp"
#include "engine/matching_engine.hpp"
#include "itch/messages.hpp"

namespace ob {

inline void PrintTo(Side s, std::ostream* os) { *os << (s == Side::Buy ? "Buy" : "Sell"); }

inline void PrintTo(const LevelView& l, std::ostream* os) {
    *os << "{price " << l.price << ", qty " << l.qty << ", orders " << l.orders << "}";
}

inline void PrintTo(const Trade& t, std::ostream* os) {
    *os << "{taker " << t.taker << ", maker " << t.maker << ", price " << t.price << ", qty "
        << t.qty << ", " << (t.taker_side == Side::Buy ? "Buy" : "Sell") << "}";
}

namespace itch {
inline void PrintTo(MsgType t, std::ostream* os) { *os << '\'' << static_cast<char>(t) << '\''; }
}  // namespace itch

}  // namespace ob

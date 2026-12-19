#pragma once
#include <array>
#include <cstddef>
#include <type_traits>

#include "common/types.hpp"

namespace ob::itch {

// ITCH 5.0 message types. Each value is the type byte on the wire.
enum class MsgType : char {
    SystemEvent = 'S',
    StockDirectory = 'R',
    TradingAction = 'H',
    RegShoRestriction = 'Y',
    ParticipantPosition = 'L',
    MwcbDeclineLevel = 'V',
    MwcbStatus = 'W',
    IpoQuotingPeriod = 'K',
    LuldAuctionCollar = 'J',
    OperationalHalt = 'h',
    AddOrder = 'A',
    AddOrderMpid = 'F',
    OrderExecuted = 'E',
    OrderExecutedPrice = 'C',
    OrderCancel = 'X',
    OrderDelete = 'D',
    OrderReplace = 'U',
    Trade = 'P',
    CrossTrade = 'Q',
    BrokenTrade = 'B',
    Noii = 'I',
    Rpii = 'N',
    // Not an ITCH type. Used in-process to tell the consumer thread that the stream is over.
    EndOfStream = '~',
};

// Length of each message on the wire, counting the type byte but not the 2-byte length
// prefix (Nasdaq TotalView-ITCH 5.0 spec, section 4). Returns 0 for types not listed.
// The parser should frame messages using the length prefix; this table is for validation.
[[nodiscard]] constexpr std::size_t expected_length(char type) noexcept {
    switch (type) {
        case 'S': return 12;
        case 'R': return 39;
        case 'H': return 25;
        case 'Y': return 20;
        case 'L': return 26;
        case 'V': return 35;
        case 'W': return 12;
        case 'K': return 28;
        case 'J': return 35;
        case 'h': return 21;
        case 'A': return 36;
        case 'F': return 40;
        case 'E': return 31;
        case 'C': return 36;
        case 'X': return 23;
        case 'D': return 19;
        case 'U': return 35;
        case 'P': return 44;
        case 'Q': return 40;
        case 'B': return 19;
        case 'I': return 50;
        case 'N': return 20;
        default: return 0;
    }
}

// One decoded message, flattened into a single fixed-size struct.
//
// Why not std::variant<AddOrder, OrderExecuted, ...>? This struct crosses the SPSC queue, so
// it should be trivially copyable, fixed size and fit in one cache line. A flat struct with
// a type tag is all three. Fields a message type doesn't use stay zero.
struct Msg {
    MsgType type{};
    Side side{};                   // A F
    Locate locate{};               // every message
    Timestamp ts{};                // every message: ns since midnight
    OrderId order_id{};            // A F E C X D; for U, the original order ref
    OrderId new_order_id{};        // U: the new order ref
    Qty qty{};                     // A F: shares; E C: executed; X: cancelled; U: new shares;
                                   // Q: cross shares (saturated to 32 bits)
    Price price{};                 // A F U: limit price; C: execution price; Q: cross price
    std::array<char, 8> symbol{};  // R A F Q: ticker, space-padded
    char event_code{};             // S: 'O' 'S' 'Q' 'M' 'E' 'C'
    char cross_type{};             // Q: 'O' opening, 'C' closing, 'H' halt/IPO, 'I' intraday
};

static_assert(std::is_trivially_copyable_v<Msg>);
static_assert(sizeof(Msg) <= kCacheLine, "Msg should fit in one cache line");

}  // namespace ob::itch

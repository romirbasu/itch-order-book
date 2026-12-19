// Replays a whole ITCH day single-threaded and writes the evidence used to check the books
// against independent sources (docs/REAL_DAY.md):
//
//   day_audit <itch-file> <out-dir> [snapshot_every=25000000] [symbols=AAPL,MSFT,...] [profile]
//
//   <out-dir>/snapshots_cpp.csv  top 5 levels per side of each chosen symbol, taken after every
//                                `snapshot_every` messages and once at the end of the file.
//                                tools/reference_book.py writes the same file from its own,
//                                independent parser and book, so the two can be diffed.
//   <out-dir>/activity.csv       live orders across all books at each snapshot point, and the
//                                time spent parsing + applying the messages since the last one.
//   profile (optional 5th arg)   time every apply() with rdtsc and print the symbols whose books
//                                cost the most. Adds ~10% overhead, so throughput is not reported.
//   <out-dir>/crosses.csv        every Cross Trade ('Q'): opening, closing, halt and IPO
//                                auction prints, to compare with published closing prices.
//   stdout                       message counts, throughput, and a health check of every book:
//                                invariants, crossed books, order refs the book never saw.
//
// Snapshot points are message counts, not times, so both implementations agree on exactly
// which state to compare. The ITCH timestamp of the last applied message is recorded too.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "book/book_builder.hpp"
#include "common/platform.hpp"
#include "itch/mapped_file.hpp"
#include "itch/parser.hpp"
#include "stats/histogram.hpp"

namespace {

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    for (std::string item; std::getline(ss, item, sep);) {
        if (!item.empty()) out.push_back(item);
    }
    return out;
}

std::string trim_symbol(const std::array<char, 8>& s) {
    std::string v(s.data(), s.size());
    while (!v.empty() && (v.back() == ' ' || v.back() == '\0')) v.pop_back();
    return v;
}

// Prices are written as the raw ITCH integer (4 implied decimals) so the diff is exact.
void write_snapshot(std::ofstream& out, const ob::BookBuilder& builder,
                    const std::vector<std::pair<std::string, ob::Locate>>& tracked,
                    std::uint64_t msg_count, ob::Timestamp ts) {
    for (const auto& [sym, locate] : tracked) {
        const ob::OrderBook* book = builder.book(locate);
        for (const ob::Side side : {ob::Side::Buy, ob::Side::Sell}) {
            if (book == nullptr) continue;
            const auto levels = book->depth(side, 5);
            for (std::size_t i = 0; i < levels.size(); ++i) {
                out << msg_count << ',' << ts << ',' << sym << ','
                    << (side == ob::Side::Buy ? 'B' : 'S') << ',' << i << ',' << levels[i].price
                    << ',' << levels[i].qty << ',' << levels[i].orders << '\n';
            }
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s <itch-file> <out-dir> [snapshot_every] [symbols]\n",
                     argv[0]);
        return 2;
    }
    const std::string path = argv[1];
    const std::filesystem::path out_dir = argv[2];
    const std::uint64_t every = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : 25'000'000;
    const auto symbols =
        split(argc > 4 ? argv[4] : "AAPL,MSFT,AMZN,GOOGL,FB,TSLA,NVDA,SPY,QQQ,IWM", ',');
    const bool profile = argc > 5 && std::string_view(argv[5]) == "profile";
    if (every == 0) {
        std::fprintf(stderr, "snapshot_every must be > 0\n");
        return 2;
    }

    try {
        std::filesystem::create_directories(out_dir);
        // Binary mode: plain '\n' on every platform, so the file is byte-identical to the one
        // tools/reference_book.py writes and the two can be compared with one checksum.
        std::ofstream snaps(out_dir / "snapshots_cpp.csv", std::ios::binary);
        std::ofstream crosses(out_dir / "crosses.csv", std::ios::binary);
        std::ofstream activity(out_dir / "activity.csv", std::ios::binary);
        snaps << "msg_count,ts,symbol,side,level,price,qty,orders\n";
        crosses << "symbol,cross_type,ts,price,shares\n";
        activity << "msg_count,ts,live_orders,chunk_ns\n";

        ob::itch::MappedFile file(path);
        ob::itch::Parser parser(file.bytes());
        ob::BookBuilder builder(1u << 22);

        // Stock Directory messages all arrive before any orders, but resolve the tracked
        // symbols lazily anyway so the tool also works on files that start mid-stream.
        std::vector<std::pair<std::string, ob::Locate>> tracked;
        auto resolve = [&] {
            if (tracked.size() == symbols.size()) return;
            tracked.clear();
            for (const auto& s : symbols) {
                if (const auto loc = builder.find_locate(s)) tracked.emplace_back(s, *loc);
            }
        };

        std::uint64_t n = 0;
        std::uint64_t crosses_seen = 0;
        std::size_t peak_live = 0;
        ob::itch::Msg m;
        ob::Timestamp last_ts = 0;
        std::vector<std::uint64_t> cycles(std::size_t{ob::kMaxLocate} + 1);  // profile mode only
        std::vector<std::uint64_t> msgs(std::size_t{ob::kMaxLocate} + 1);
        std::uint64_t worst_cycles = 0, worst_index = 0;
        ob::Locate worst_locate = 0;
        char worst_type = 0;
        ob::LatencyHistogram update_ns;  // profile mode: time of each book-changing apply()
        if (profile) ob::TscClock::calibrate();

        const auto t0 = std::chrono::steady_clock::now();
        auto chunk_start = t0;
        while (parser.next(m)) {
            if (profile) {
                const std::uint64_t a = ob::rdtsc();
                builder.apply(m);
                const std::uint64_t d = ob::rdtsc() - a;
                cycles[m.locate] += d;
                switch (m.type) {  // only messages that change a book, not directory/admin
                    case ob::itch::MsgType::AddOrder:
                    case ob::itch::MsgType::AddOrderMpid:
                    case ob::itch::MsgType::OrderExecuted:
                    case ob::itch::MsgType::OrderExecutedPrice:
                    case ob::itch::MsgType::OrderCancel:
                    case ob::itch::MsgType::OrderDelete:
                    case ob::itch::MsgType::OrderReplace:
                        update_ns.record(ob::TscClock::to_ns(d));
                        break;
                    default:
                        break;
                }
                ++msgs[m.locate];
                if (d > worst_cycles) {
                    worst_cycles = d;
                    worst_index = n;
                    worst_locate = m.locate;
                    worst_type = static_cast<char>(m.type);
                }
            } else {
                builder.apply(m);
            }
            ++n;
            last_ts = m.ts;
            if (m.type == ob::itch::MsgType::CrossTrade) {
                ++crosses_seen;
                crosses << trim_symbol(m.symbol) << ',' << m.cross_type << ',' << m.ts << ','
                        << m.price << ',' << m.qty << '\n';
            }
            if (n % every == 0) {
                const auto chunk_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::steady_clock::now() - chunk_start)
                                          .count();
                resolve();
                write_snapshot(snaps, builder, tracked, n, last_ts);
                std::size_t live = 0;
                for (std::size_t loc = 0; loc <= ob::kMaxLocate; ++loc) {
                    if (const auto* b = builder.book(static_cast<ob::Locate>(loc))) {
                        live += b->order_count();
                    }
                }
                peak_live = std::max(peak_live, live);
                activity << n << ',' << last_ts << ',' << live << ',' << chunk_ns << '\n';
                std::fprintf(stderr, "  %6.0fM messages, ITCH time %02llu:%02llu, %zu live orders\n",
                             static_cast<double>(n) / 1e6,
                             static_cast<unsigned long long>(last_ts / 3'600'000'000'000ull),
                             static_cast<unsigned long long>(last_ts / 60'000'000'000ull % 60),
                             live);
                chunk_start = std::chrono::steady_clock::now();  // snapshot work not counted
            }
        }
        const auto t1 = std::chrono::steady_clock::now();
        resolve();
        if (n % every != 0) write_snapshot(snaps, builder, tracked, n, last_ts);
        const double secs = std::chrono::duration<double>(t1 - t0).count();

        // Health check across every book.
        std::size_t books = 0, end_orders = 0, bad = 0, crossed = 0;
        for (std::size_t loc = 0; loc <= ob::kMaxLocate; ++loc) {
            const auto* b = builder.book(static_cast<ob::Locate>(loc));
            if (b == nullptr) continue;
            ++books;
            end_orders += b->order_count();
            const std::string problem = b->check_invariants();
            if (!problem.empty()) {
                if (++bad <= 5) {
                    std::printf("invariant failure in %s: %s\n",
                                std::string(builder.symbol(static_cast<ob::Locate>(loc))).c_str(),
                                problem.c_str());
                }
            }
            if (b->crossed()) {
                if (++crossed <= 5) {
                    std::printf("crossed book at end of day: %s\n",
                                std::string(builder.symbol(static_cast<ob::Locate>(loc))).c_str());
                }
            }
        }

        if (profile) {
            std::vector<std::size_t> order(cycles.size());
            for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
            std::sort(order.begin(), order.end(),
                      [&](std::size_t a, std::size_t b) { return cycles[a] > cycles[b]; });
            std::uint64_t total = 0;
            for (const auto c : cycles) total += c;
            std::printf("profile: apply() time by symbol (top 15 of %zu books)\n", books);
            std::printf("  %-8s %12s %8s %10s %8s\n", "symbol", "messages", "ns/msg", "share", "cum");
            double cum = 0;
            for (std::size_t k = 0; k < 15; ++k) {
                const std::size_t loc = order[k];
                if (msgs[loc] == 0) break;
                const double share = 100.0 * static_cast<double>(cycles[loc]) / static_cast<double>(total);
                cum += share;
                std::printf("  %-8s %12llu %8.0f %9.1f%% %7.1f%%\n",
                            std::string(builder.symbol(static_cast<ob::Locate>(loc))).c_str(),
                            static_cast<unsigned long long>(msgs[loc]),
                            static_cast<double>(ob::TscClock::to_ns(cycles[loc])) / static_cast<double>(msgs[loc]),
                            share, cum);
            }
            std::fflush(stdout);
            update_ns.print(std::cout, "book update latency, one apply() per message (rdtsc, includes ~10 ns timer cost)");
            std::cout.flush();
            std::printf("  slowest single apply(): %.1f us, message %llu, type %c, symbol %s\n",
                        static_cast<double>(ob::TscClock::to_ns(worst_cycles)) / 1e3,
                        static_cast<unsigned long long>(worst_index), worst_type,
                        std::string(builder.symbol(worst_locate)).c_str());
        }

        const auto& st = builder.stats();
        std::printf("messages            %llu (%.2f GB) in %.2f s, %.2f M msg/s single-threaded\n",
                    static_cast<unsigned long long>(n), static_cast<double>(parser.size()) / 1e9,
                    secs, secs > 0 ? static_cast<double>(n) / secs / 1e6 : 0.0);
        std::printf("book updates        %llu\n", static_cast<unsigned long long>(st.book_updates));
        std::printf("unknown order refs  %llu\n", static_cast<unsigned long long>(st.unknown_order));
        std::printf("cross trades        %llu\n", static_cast<unsigned long long>(crosses_seen));
        std::printf("books               %zu (invariant failures %zu, crossed at end %zu)\n", books,
                    bad, crossed);
        std::printf("live orders         peak at snapshots %zu, at end of file %zu\n", peak_live,
                    end_orders);
        std::printf("tracked symbols     %zu of %zu found\n", tracked.size(), symbols.size());
        if (parser.offset() != parser.size()) {
            std::printf("warning: stopped at byte %zu of %zu\n", parser.offset(), parser.size());
            return 1;
        }
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "error: %s\n", ex.what());
        return 1;
    }
    return 0;
}

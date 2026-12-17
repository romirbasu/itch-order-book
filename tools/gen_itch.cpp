// Writes a synthetic ITCH 5.0 file, for benchmarking replay without the multi-GB sample day.
//
//   gen_itch <out-file> [messages=20000000] [symbols=500] [seed=1]
//
// The message mix is modelled loosely on a real Nasdaq day, where adds and deletes dominate:
// about 45% add, 38% delete, 8% replace, 4% execute, 2% partial cancel, 3% other (trades).
// Each symbol's mid price does a random walk, and new orders land within 50 ticks of it, so
// books stay realistically deep near the top. Activity is skewed toward a few hot symbols.
// It is NOT real data: report results from it as synthetic.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "itch_builder.hpp"

using namespace ob;

namespace {

struct Live {
    OrderId id;
    Side side;
    Qty qty;
};

struct Symbol {
    std::string name;
    Price mid;
    std::vector<Live> live;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <out-file> [messages] [symbols] [seed]\n", argv[0]);
        return 2;
    }
    const std::uint64_t total = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 20'000'000;
    const int nsym = argc > 3 ? std::atoi(argv[3]) : 500;
    const std::uint64_t seed = argc > 4 ? std::strtoull(argv[4], nullptr, 10) : 1;

    std::mt19937_64 rng(seed);
    std::ofstream out(argv[1], std::ios::binary);
    if (!out) {
        std::fprintf(stderr, "cannot open %s\n", argv[1]);
        return 1;
    }
    test::ItchBuilder b;
    const auto flush = [&] {
        out.write(reinterpret_cast<const char*>(b.span().data()),
                  static_cast<std::streamsize>(b.size()));
        b.clear();
    };

    std::vector<Symbol> syms(static_cast<std::size_t>(nsym));
    Timestamp ts = 34'200'000'000'000ull;  // 09:30
    b.system_event(0, ts, 'O');
    for (int i = 0; i < nsym; ++i) {
        syms[static_cast<std::size_t>(i)].name = "S" + std::to_string(i);
        syms[static_cast<std::size_t>(i)].mid = static_cast<Price>(100'000 + rng() % 4'000'000);
        b.stock_directory(static_cast<Locate>(i + 1), syms[static_cast<std::size_t>(i)].name);
    }

    // Zipf-like skew: symbol k is picked with weight 1/(k+1).
    std::vector<double> weights(static_cast<std::size_t>(nsym));
    for (int i = 0; i < nsym; ++i) weights[static_cast<std::size_t>(i)] = 1.0 / (i + 1);
    std::discrete_distribution<int> pick_sym(weights.begin(), weights.end());

    OrderId next_id = 1;
    std::uint64_t match = 1;
    for (std::uint64_t n = 0; n < total; ++n) {
        ts += 1 + rng() % 100;
        const int si = pick_sym(rng);
        Symbol& s = syms[static_cast<std::size_t>(si)];
        const auto loc = static_cast<Locate>(si + 1);
        if (rng() % 64 == 0) s.mid = static_cast<Price>(s.mid + (rng() % 2 ? 100 : -100));
        const auto rnd = rng() % 100;

        const auto new_price = [&](Side side) {
            const auto off = static_cast<Price>(100 + (rng() % 50) * 100);  // 1..50 ticks of $0.01
            return side == Side::Buy ? s.mid - off : s.mid + off;
        };

        if (rnd < 45 || s.live.size() < 20) {
            const Side side = rng() % 2 ? Side::Buy : Side::Sell;
            const Qty qty = static_cast<Qty>(100 * (1 + rng() % 10));
            b.add_order(loc, ts, next_id, side, qty, s.name, new_price(side));
            s.live.push_back({next_id++, side, qty});
        } else if (rnd < 97) {
            const std::size_t k = rng() % s.live.size();
            Live& o = s.live[k];
            bool gone = false;
            if (rnd < 83) {
                b.order_delete(loc, ts, o.id);
                gone = true;
            } else if (rnd < 91) {
                const Qty qty = static_cast<Qty>(100 * (1 + rng() % 10));
                b.order_replace(loc, ts, o.id, next_id, qty, new_price(o.side));
                o = {next_id++, o.side, qty};
            } else if (rnd < 95) {
                const Qty q = std::min<Qty>(o.qty, static_cast<Qty>(100 * (1 + rng() % 3)));
                b.order_executed(loc, ts, o.id, q, match++);
                o.qty -= q;
                gone = o.qty == 0;
            } else {
                const Qty q = static_cast<Qty>(o.qty / 2);
                if (q > 0) {
                    b.order_cancel(loc, ts, o.id, q);
                    o.qty -= q;
                } else {
                    b.order_delete(loc, ts, o.id);
                    gone = true;
                }
            }
            if (gone) {
                s.live[k] = s.live.back();
                s.live.pop_back();
            }
        } else {
            b.raw('P', 44, loc, ts);  // non-displayed trade: the book ignores it
        }
        if (b.size() > (64u << 20)) flush();
    }
    b.system_event(0, ts + 1, 'C');
    flush();
    std::printf("wrote %llu messages for %d symbols to %s\n",
                static_cast<unsigned long long>(total), nsym, argv[1]);
    return 0;
}

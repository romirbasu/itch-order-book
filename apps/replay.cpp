// Phases 4 and 5: parser thread -> SPSC queue -> book-builder thread, with latency histograms.
//
//   replay <itch-file> [symbol=AAPL] [producer_cpu=2] [consumer_cpu=4] [rate_msgs_per_sec=0] [nobook]
//
// nobook: the consumer dequeues and timestamps but skips the book update. Used to tell stalls
// caused by book work apart from stalls caused by the machine (docs/REAL_DAY.md).
//
// Pick two physical cores that share an L3 cache (on Linux: lscpu -e).
//
// Unpaced (rate omitted or 0): the producer reads from memory far faster than the consumer
// applies updates, so the queue sits full and latency is mostly time spent waiting in the
// queue. Good for throughput, meaningless as a latency number.
//
// Paced (rate > 0): message i is scheduled at t0 + i / rate and latency is measured from that
// *scheduled* time, not from when the producer got around to pushing it. If the system stalls,
// every message delayed by the stall is charged for it. That avoids coordinated omission, where
// a stalled producer silently stops generating the slow samples.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#include "book/book_builder.hpp"
#include "common/platform.hpp"
#include "itch/mapped_file.hpp"
#include "itch/parser.hpp"
#include "queue/spsc_queue.hpp"
#include "stats/histogram.hpp"

namespace {

struct Envelope {
    ob::itch::Msg msg;
    std::uint64_t enqueue_tsc;
};

using Queue = ob::SpscQueue<Envelope, std::size_t{1} << 16>;

void print_book(const ob::OrderBook& book, const std::string& symbol) {
    std::printf("\n%s, top 5 levels (price x shares, orders)\n", symbol.c_str());
    const auto asks = book.depth(ob::Side::Sell, 5);
    for (auto it = asks.rbegin(); it != asks.rend(); ++it) {
        std::printf("  ask %11.4f x %9u (%u)\n", it->price / 1e4, it->qty, it->orders);
    }
    std::printf("  -----------------------------\n");
    for (const auto& l : book.depth(ob::Side::Buy, 5)) {
        std::printf("  bid %11.4f x %9u (%u)\n", l.price / 1e4, l.qty, l.orders);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <itch-file> [symbol] [producer_cpu] [consumer_cpu]\n",
                     argv[0]);
        return 2;
    }
    const std::string path = argv[1];
    const std::string symbol = argc > 2 ? argv[2] : "AAPL";
    const int producer_cpu = argc > 3 ? std::atoi(argv[3]) : 2;
    const int consumer_cpu = argc > 4 ? std::atoi(argv[4]) : 4;
    const double rate = argc > 5 ? std::atof(argv[5]) : 0.0;
    const bool skip_book = argc > 6 && std::string(argv[6]) == "nobook";

    try {
        auto queue = std::make_unique<Queue>();
        {
            Envelope probe{};
            if (!queue->try_push(probe) || !queue->try_pop(probe)) {
                std::fprintf(stderr, "SpscQueue isn't implemented yet (phase 4)\n");
                return 1;
            }
        }

        ob::TscClock::calibrate();
        ob::itch::MappedFile file(path);
        ob::BookBuilder builder;
        ob::LatencyHistogram queue_latency;  // enqueue -> dequeue
        ob::LatencyHistogram total_latency;  // enqueue -> book updated

        std::thread consumer([&] {
            if (!ob::pin_current_thread(consumer_cpu)) std::fprintf(stderr, "consumer not pinned\n");
            Envelope e;
            for (;;) {
                if (!queue->try_pop(e)) continue;  // busy-spin: lowest latency, burns a core
                const std::uint64_t dequeued = ob::rdtsc();
                if (e.msg.type == ob::itch::MsgType::EndOfStream) break;
                if (!skip_book) builder.apply(e.msg);
                const std::uint64_t applied = ob::rdtsc();
                // TSCs on different cores can disagree by a few ticks; never let a tiny
                // negative difference wrap around to a huge unsigned latency.
                const auto since = [&](std::uint64_t t) {
                    return t > e.enqueue_tsc ? ob::TscClock::to_ns(t - e.enqueue_tsc) : 0;
                };
                queue_latency.record(since(dequeued));
                total_latency.record(since(applied));
            }
        });

        if (!ob::pin_current_thread(producer_cpu)) std::fprintf(stderr, "producer not pinned\n");
        ob::itch::Parser parser(file.bytes());
        Envelope e{};
        std::uint64_t sent = 0;
        const double ticks_per_msg = rate > 0 ? 1e9 / rate / ob::TscClock::ns_per_tick() : 0.0;
        const std::uint64_t t0 = ob::rdtsc();
        while (parser.next(e.msg)) {
            if (rate > 0) {
                const auto due = t0 + static_cast<std::uint64_t>(static_cast<double>(sent) * ticks_per_msg);
                while (ob::rdtsc() < due) {
                }
                e.enqueue_tsc = due;  // charge latency from the schedule, not from the push
            } else {
                e.enqueue_tsc = ob::rdtsc();
            }
            while (!queue->try_push(e)) {
            }
            ++sent;
        }
        e = Envelope{};
        e.msg.type = ob::itch::MsgType::EndOfStream;
        while (!queue->try_push(e)) {
        }
        consumer.join();  // also makes the consumer's writes visible to this thread
        const double secs = static_cast<double>(ob::TscClock::to_ns(ob::rdtsc() - t0)) / 1e9;

        std::printf("%llu messages in %.3f s (%.2f M msg/s)\n",
                    static_cast<unsigned long long>(sent), secs,
                    secs > 0 ? static_cast<double>(sent) / secs / 1e6 : 0.0);
        const auto& st = builder.stats();
        std::printf("book updates %llu, unknown order refs %llu\n\n",
                    static_cast<unsigned long long>(st.book_updates),
                    static_cast<unsigned long long>(st.unknown_order));
        queue_latency.print(std::cout, "queue hop (enqueue -> dequeue)");
        total_latency.print(std::cout, "end to end (enqueue -> book updated)");

        if (const auto locate = builder.find_locate(symbol)) {
            if (const ob::OrderBook* book = builder.book(*locate)) {
                print_book(*book, symbol);
                const std::string problem = book->check_invariants();
                if (!problem.empty()) std::printf("invariant check: %s\n", problem.c_str());
            }
        } else {
            std::printf("\nsymbol %s not found in the stock directory\n", symbol.c_str());
        }
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "error: %s\n", ex.what());
        return 1;
    }
    return 0;
}

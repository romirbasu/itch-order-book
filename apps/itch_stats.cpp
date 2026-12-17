// Phase 1 milestone: count every ITCH message type in a file and report parse throughput.
//
//   itch_stats <itch-file>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>

#include "itch/mapped_file.hpp"
#include "itch/parser.hpp"

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <itch-file>\n", argv[0]);
        return 2;
    }
    try {
        ob::itch::MappedFile file(argv[1]);
        ob::itch::Parser parser(file.bytes());

        std::array<std::uint64_t, 256> counts{};
        std::uint64_t total = 0;
        ob::itch::Msg m;

        const auto t0 = std::chrono::steady_clock::now();
        while (parser.next(m)) {
            ++counts[static_cast<unsigned char>(m.type)];
            ++total;
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double secs = std::chrono::duration<double>(t1 - t0).count();

        std::printf("type %16s\n", "count");
        for (int t = 0; t < 256; ++t) {
            if (counts[t] != 0) {
                std::printf("  %c  %16llu\n", t, static_cast<unsigned long long>(counts[t]));
            }
        }
        std::printf("total %15llu messages, %.2f GB in %.3f s", static_cast<unsigned long long>(total),
                    static_cast<double>(parser.size()) / 1e9, secs);
        if (secs > 0) std::printf(" (%.1f M msg/s)", static_cast<double>(total) / secs / 1e6);
        std::printf("\n");

        if (parser.offset() != parser.size()) {
            std::printf("warning: stopped at byte %zu of %zu (truncated file, or a parser bug)\n",
                        parser.offset(), parser.size());
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
    return 0;
}

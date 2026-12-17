#include "stats/histogram.hpp"

#include <iomanip>
#include <ostream>

namespace ob {

// TODO(phase 5)
std::size_t LatencyHistogram::bucket_index(std::uint64_t value) noexcept { return 0; }

// TODO(phase 5)
std::uint64_t LatencyHistogram::bucket_value(std::size_t index) noexcept { return 0; }

// TODO(phase 5): bump the bucket, count_, min_ and max_.
void LatencyHistogram::record(std::uint64_t value) noexcept {}

// TODO(phase 5)
void LatencyHistogram::merge(const LatencyHistogram& other) noexcept {}

// TODO(phase 5): walk buckets from the bottom, accumulating counts until you reach
// ceil(p / 100 * count_) samples. Clamp the answer to max_.
std::uint64_t LatencyHistogram::percentile(double p) const noexcept { return 0; }

void LatencyHistogram::print(std::ostream& os, std::string_view title) const {
    os << title << ": " << count_ << " samples\n";
    if (count_ == 0) return;
    const auto row = [&](const char* name, std::uint64_t v) {
        os << "  " << std::left << std::setw(7) << name << std::right << std::setw(12) << v
           << " ns\n";
    };
    row("min", min());
    row("p50", percentile(50));
    row("p90", percentile(90));
    row("p99", percentile(99));
    row("p99.9", percentile(99.9));
    row("p99.99", percentile(99.99));
    row("max", max());
}

}  // namespace ob

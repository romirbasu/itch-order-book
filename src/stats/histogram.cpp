#include "stats/histogram.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <ostream>

namespace ob {

std::size_t LatencyHistogram::bucket_index(std::uint64_t v) noexcept {
    if (v < 256) return static_cast<std::size_t>(v);
    const int k = std::bit_width(v) - 1;
    const std::size_t sub = (v >> (k - 7)) & 127;
    return 256 + static_cast<std::size_t>(k - 8) * 128 + sub;
}

std::uint64_t LatencyHistogram::bucket_value(std::size_t i) noexcept {
    if (i < 256) return i;
    const std::size_t g = (i - 256) / 128, sub = (i - 256) % 128;
    const int k = static_cast<int>(g) + 8;
    const std::uint64_t lo = (std::uint64_t{1} << k) + (std::uint64_t{sub} << (k - 7));
    return lo + ((std::uint64_t{1} << (k - 7)) - 1);
}

void LatencyHistogram::record(std::uint64_t v) noexcept {
    ++counts_[bucket_index(v)];
    ++count_;
    if (v < min_) min_ = v;
    if (v > max_) max_ = v;
}

void LatencyHistogram::merge(const LatencyHistogram& o) noexcept {
    for (std::size_t i = 0; i < kBuckets; ++i) counts_[i] += o.counts_[i];
    count_ += o.count_;
    if (o.min_ < min_) min_ = o.min_;
    if (o.max_ > max_) max_ = o.max_;
}

std::uint64_t LatencyHistogram::percentile(double p) const noexcept {
    if (count_ == 0) return 0;
    auto target = static_cast<std::uint64_t>(std::ceil(p / 100.0 * static_cast<double>(count_)));
    if (target == 0) target = 1;
    std::uint64_t cum = 0;
    for (std::size_t i = 0; i < kBuckets; ++i) {
        cum += counts_[i];
        if (cum >= target) return std::min(bucket_value(i), max_);
    }
    return max_;
}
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

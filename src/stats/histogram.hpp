#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <limits>
#include <string_view>

namespace ob {

// Fixed-memory latency histogram with bounded relative error, in the style of HdrHistogram.
// record() must be O(1) with no allocation, because it runs inside the measured loop.
//
// Bucket scheme (log-linear):
//  - values below 2^(kSubBits + 1) each get their own bucket (exact);
//  - above that, the values whose highest set bit is bit k form one group, split into
//    2^kSubBits equal-width sub-buckets.
// Relative error is then at most 2^-kSubBits: under 1% for kSubBits = 7.
class LatencyHistogram {
public:
    static constexpr int kSubBits = 7;
    static constexpr std::size_t kBuckets = std::size_t{64} << kSubBits;  // more than enough

    void record(std::uint64_t value) noexcept;
    void merge(const LatencyHistogram& other) noexcept;

    // The smallest value v such that at least p% of samples are <= v (to bucket precision,
    // and never above max()). p is in [0, 100]. Returns 0 if empty.
    [[nodiscard]] std::uint64_t percentile(double p) const noexcept;

    [[nodiscard]] std::uint64_t count() const noexcept { return count_; }
    [[nodiscard]] std::uint64_t min() const noexcept { return count_ ? min_ : 0; }
    [[nodiscard]] std::uint64_t max() const noexcept { return max_; }

    // Prints count, min, p50, p90, p99, p99.9, p99.99 and max.
    void print(std::ostream& os, std::string_view title) const;

private:
    // TODO(phase 5): map a value to its bucket, and a bucket back to a value (its upper bound
    // works well). std::bit_width helps.
    static std::size_t bucket_index(std::uint64_t value) noexcept;
    static std::uint64_t bucket_value(std::size_t index) noexcept;

    std::array<std::uint64_t, kBuckets> counts_{};
    std::uint64_t count_ = 0;
    std::uint64_t min_ = std::numeric_limits<std::uint64_t>::max();
    std::uint64_t max_ = 0;
};

}  // namespace ob

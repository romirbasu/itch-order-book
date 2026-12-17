// Phase 5: the latency histogram.
#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

#include "stats/histogram.hpp"

using namespace ob;

TEST(Histogram, EmptyReportsZeros) {
    LatencyHistogram h;
    EXPECT_EQ(h.count(), 0u);
    EXPECT_EQ(h.min(), 0u);
    EXPECT_EQ(h.max(), 0u);
    EXPECT_EQ(h.percentile(50), 0u);
}

TEST(Histogram, TracksCountMinAndMaxExactly) {
    LatencyHistogram h;
    h.record(42);
    h.record(5);
    h.record(1'000'003);
    EXPECT_EQ(h.count(), 3u);
    EXPECT_EQ(h.min(), 5u);
    EXPECT_EQ(h.max(), 1'000'003u);
    EXPECT_EQ(h.percentile(100), 1'000'003u);  // clamped to max, not a bucket edge
}

TEST(Histogram, SmallValuesAreExact) {
    LatencyHistogram h;
    for (std::uint64_t v = 0; v < 100; ++v) h.record(v);
    EXPECT_EQ(h.percentile(50), 49u);
    EXPECT_EQ(h.percentile(99), 98u);
    EXPECT_EQ(h.percentile(100), 99u);
}

TEST(Histogram, PercentilesWithinOnePercent) {
    LatencyHistogram h;
    for (std::uint64_t v = 1; v <= 100'000; ++v) h.record(v);
    for (const double p : {10.0, 50.0, 90.0, 99.0, 99.9}) {
        const double expected = p / 100.0 * 100'000.0;
        EXPECT_NEAR(static_cast<double>(h.percentile(p)), expected, expected * 0.01) << "p" << p;
    }
}

TEST(Histogram, HandlesTheWholeRange) {
    LatencyHistogram h;
    h.record(std::numeric_limits<std::uint64_t>::max());
    h.record(std::uint64_t{1} << 40);
    EXPECT_EQ(h.count(), 2u);
    EXPECT_EQ(h.max(), std::numeric_limits<std::uint64_t>::max());
    const double p50 = static_cast<double>(h.percentile(50));
    EXPECT_NEAR(p50, static_cast<double>(std::uint64_t{1} << 40), p50 * 0.01);
}

TEST(Histogram, MergeCombinesSamples) {
    LatencyHistogram a, b;
    for (std::uint64_t v = 1; v <= 50; ++v) a.record(v);
    for (std::uint64_t v = 51; v <= 100; ++v) b.record(v);
    a.merge(b);
    EXPECT_EQ(a.count(), 100u);
    EXPECT_EQ(a.min(), 1u);
    EXPECT_EQ(a.max(), 100u);
    EXPECT_EQ(a.percentile(50), 50u);
}

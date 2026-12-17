// Phase 4: the SPSC queue. Single-threaded behaviour first, then a two-thread stress test.
// Run these under ThreadSanitizer too (the tsan preset, on Linux).
#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <thread>

#include "itch/messages.hpp"
#include "queue/spsc_queue.hpp"

using namespace ob;

using Small = SpscQueue<std::uint64_t, 8>;

TEST(SpscQueue, StartsEmpty) {
    auto q = std::make_unique<Small>();
    std::uint64_t v = 0;
    EXPECT_FALSE(q->try_pop(v));
}

TEST(SpscQueue, PopsWhatWasPushed) {
    auto q = std::make_unique<Small>();
    ASSERT_TRUE(q->try_push(42));
    std::uint64_t v = 0;
    ASSERT_TRUE(q->try_pop(v));
    EXPECT_EQ(v, 42u);
    EXPECT_FALSE(q->try_pop(v));
}

TEST(SpscQueue, IsFifo) {
    auto q = std::make_unique<Small>();
    for (std::uint64_t i = 0; i < 5; ++i) ASSERT_TRUE(q->try_push(i));
    for (std::uint64_t i = 0; i < 5; ++i) {
        std::uint64_t v = 99;
        ASSERT_TRUE(q->try_pop(v));
        EXPECT_EQ(v, i);
    }
}

TEST(SpscQueue, HoldsExactlyCapacityItems) {
    auto q = std::make_unique<Small>();
    for (std::uint64_t i = 0; i < Small::capacity(); ++i) ASSERT_TRUE(q->try_push(i)) << i;
    EXPECT_FALSE(q->try_push(999));
    std::uint64_t v = 0;
    ASSERT_TRUE(q->try_pop(v));
    EXPECT_EQ(v, 0u);
    EXPECT_TRUE(q->try_push(8));
    EXPECT_FALSE(q->try_push(9));
}

TEST(SpscQueue, WrapsAroundManyTimes) {
    auto q = std::make_unique<Small>();
    std::uint64_t next_in = 0, next_out = 0;
    for (int round = 0; round < 1000; ++round) {
        for (int k = 0; k < 5; ++k) ASSERT_TRUE(q->try_push(next_in++));
        for (int k = 0; k < 5; ++k) {
            std::uint64_t v = 0;
            ASSERT_TRUE(q->try_pop(v));
            ASSERT_EQ(v, next_out++);
        }
    }
}

TEST(SpscQueue, CarriesWholeMessages) {
    auto q = std::make_unique<SpscQueue<itch::Msg, 4>>();
    itch::Msg in{};
    in.type = itch::MsgType::OrderReplace;
    in.order_id = 1;
    in.new_order_id = 2;
    in.qty = 300;
    in.price = 1'234'500;
    ASSERT_TRUE(q->try_push(in));
    itch::Msg out{};
    ASSERT_TRUE(q->try_pop(out));
    EXPECT_EQ(out.type, in.type);
    EXPECT_EQ(out.new_order_id, 2u);
    EXPECT_EQ(out.price, 1'234'500u);
}

namespace {

// One producer, one consumer, a long increasing sequence. Any lost, duplicated or reordered
// item shows up as a mismatch. A missing release/acquire may pass on x86 (which is strongly
// ordered) and still be wrong: that's what TSan, and ARM machines, are for.
template <bool Padded, bool Cached = true>
void stress() {
    using Q = SpscQueue<std::uint64_t, 1024, Padded, Cached>;
    auto q = std::make_unique<Q>();
    {
        std::uint64_t v = 0;  // fail fast here instead of spinning forever below
        ASSERT_TRUE(q->try_push(0));
        ASSERT_TRUE(q->try_pop(v));
    }
    constexpr std::uint64_t kCount = 2'000'000;
    std::thread producer([&] {
        for (std::uint64_t i = 1; i <= kCount; ++i) {
            while (!q->try_push(i)) {
            }
        }
    });
    std::uint64_t mismatches = 0, first_bad = 0;
    for (std::uint64_t expected = 1; expected <= kCount;) {
        std::uint64_t v = 0;
        if (!q->try_pop(v)) continue;
        if (v != expected && mismatches++ == 0) first_bad = expected;
        ++expected;
    }
    producer.join();
    EXPECT_EQ(mismatches, 0u) << "first mismatch at item " << first_bad;
}

}  // namespace

TEST(SpscQueue, TwoThreadStressPadded) { stress<true>(); }
TEST(SpscQueue, TwoThreadStressUnpadded) { stress<false>(); }
TEST(SpscQueue, TwoThreadStressWithoutCachedIndices) { stress<true, false>(); }

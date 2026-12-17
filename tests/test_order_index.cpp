// Phase 6: the open-addressing order index, checked against std::unordered_map.
#include <gtest/gtest.h>

#include <random>
#include <unordered_map>
#include <vector>

#include "book/order_index.hpp"

using namespace ob;

TEST(OrderIndex, InsertFindErase) {
    OrderIndex idx;
    Order a{}, b{};
    EXPECT_EQ(idx.find(1), nullptr);
    EXPECT_TRUE(idx.insert(1, &a));
    EXPECT_TRUE(idx.insert(2, &b));
    EXPECT_FALSE(idx.insert(1, &b));  // duplicate
    EXPECT_EQ(idx.find(1), &a);
    EXPECT_EQ(idx.find(2), &b);
    EXPECT_TRUE(idx.erase(1));
    EXPECT_FALSE(idx.erase(1));
    EXPECT_EQ(idx.find(1), nullptr);
    EXPECT_EQ(idx.find(2), &b);
    EXPECT_EQ(idx.size(), 1u);
}

TEST(OrderIndex, RejectsTheReservedKey) {
    OrderIndex idx;
    Order a{};
    EXPECT_FALSE(idx.insert(OrderIndex::kEmpty, &a));
    EXPECT_EQ(idx.size(), 0u);
}

// Random inserts and erases, including dense sequential ids like ITCH's, must agree with
// std::unordered_map at every step. Backward-shift deletion is where bugs would hide.
TEST(OrderIndex, MatchesUnorderedMapUnderRandomOperations) {
    OrderIndex idx;
    std::unordered_map<OrderId, Order*> ref;
    std::vector<Order> storage(1024);
    std::vector<OrderId> keys;
    std::mt19937_64 rng(11);
    OrderId next = 1;

    for (int i = 0; i < 200'000; ++i) {
        const auto r = rng() % 10;
        if (r < 6 || keys.empty()) {
            // Mostly sequential ids, sometimes random large ones.
            const OrderId id = (rng() % 8 == 0) ? (rng() >> 1) : next++;
            Order* v = &storage[rng() % storage.size()];
            const bool inserted = ref.emplace(id, v).second;
            ASSERT_EQ(idx.insert(id, v), inserted) << "op " << i;
            if (inserted) keys.push_back(id);
        } else {
            const std::size_t k = rng() % keys.size();
            const OrderId id = keys[k];
            ASSERT_EQ(idx.erase(id), ref.erase(id) == 1) << "op " << i;
            keys[k] = keys.back();
            keys.pop_back();
        }
        if (i % 997 == 0) {
            ASSERT_EQ(idx.size(), ref.size());
            for (const auto& [id, v] : ref) ASSERT_EQ(idx.find(id), v) << "id " << id;
            ASSERT_EQ(idx.find(next + 12345), nullptr);
        }
    }
    std::size_t seen = 0;
    idx.for_each([&](OrderId id, Order* v) {
        ++seen;
        EXPECT_EQ(ref.at(id), v);
    });
    EXPECT_EQ(seen, ref.size());
}

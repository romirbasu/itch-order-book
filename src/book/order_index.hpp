#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "book/order.hpp"

namespace ob {

// OrderId -> Order* hash table with open addressing and linear probing.
//
// Why not std::unordered_map: that's a node-based map, so every insert allocates a node and
// every lookup chases at least two pointers (bucket, then node). Here all slots sit in one flat
// array of 16-byte {key, value} pairs, four to a cache line; a lookup is usually one cache miss.
//
// Deletion uses backward-shift (no tombstones), so probe chains never fill up with dead slots.
// ITCH order refs are close to sequential, so keys are spread with Fibonacci hashing first.
// One key value is reserved to mark empty slots: insert(kEmpty, ...) is rejected.
class OrderIndex {
public:
    static constexpr OrderId kEmpty = ~OrderId{0};

    OrderIndex() { rebuild(16); }

    [[nodiscard]] Order* find(OrderId id) const noexcept {
        for (std::size_t i = home(id);; i = (i + 1) & mask_) {
            const Slot& s = slots_[i];
            if (s.key == id) return s.value;
            if (s.key == kEmpty) return nullptr;
        }
    }

    // Returns false (and changes nothing) if id is already present or is kEmpty.
    bool insert(OrderId id, Order* value) {
        if (id == kEmpty) return false;
        if ((size_ + 1) * 2 > slots_.size()) rebuild(slots_.size() * 2);  // max load 0.5
        for (std::size_t i = home(id);; i = (i + 1) & mask_) {
            Slot& s = slots_[i];
            if (s.key == id) return false;
            if (s.key == kEmpty) {
                s = {id, value};
                ++size_;
                return true;
            }
        }
    }

    bool erase(OrderId id) noexcept {
        std::size_t i = home(id);
        for (;; i = (i + 1) & mask_) {
            if (slots_[i].key == id) break;
            if (slots_[i].key == kEmpty) return false;
        }
        // Backward shift: walk the rest of the probe run and pull back any entry whose home
        // slot is not between the hole and its current position, so lookups never hit a gap.
        for (std::size_t j = i;;) {
            j = (j + 1) & mask_;
            if (slots_[j].key == kEmpty) break;
            const std::size_t h = home(slots_[j].key);
            const bool stays = (i <= j) ? (i < h && h <= j) : (i < h || h <= j);
            if (!stays) {
                slots_[i] = slots_[j];
                i = j;
            }
        }
        slots_[i].key = kEmpty;
        --size_;
        return true;
    }

    template <typename F>
    void for_each(F&& f) const {
        for (const Slot& s : slots_) {
            if (s.key != kEmpty) f(s.key, s.value);
        }
    }

    [[nodiscard]] std::size_t size() const noexcept { return size_; }

private:
    struct Slot {
        OrderId key;
        Order* value;
    };

    [[nodiscard]] std::size_t home(OrderId id) const noexcept {
        return static_cast<std::size_t>((id * 0x9E3779B97F4A7C15ull) >> shift_);
    }

    void rebuild(std::size_t capacity) {
        std::vector<Slot> old = std::move(slots_);
        slots_.assign(capacity, Slot{kEmpty, nullptr});
        mask_ = capacity - 1;
        shift_ = 64;
        for (std::size_t c = capacity; c > 1; c >>= 1) --shift_;
        size_ = 0;
        for (const Slot& s : old) {
            if (s.key != kEmpty) insert(s.key, s.value);
        }
    }

    std::vector<Slot> slots_;
    std::size_t mask_ = 0;
    int shift_ = 64;
    std::size_t size_ = 0;
};

}  // namespace ob

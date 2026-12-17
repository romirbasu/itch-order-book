#pragma once
#include "book/order.hpp"
#include "book/slab_pool.hpp"

namespace ob {

// Owns every Order. Books borrow pointers from it and give them back on removal.
// A slab pool rather than new/delete: no heap traffic on the hot path, and orders that were
// allocated together sit together in memory.
using OrderPool = SlabPool<Order>;

}  // namespace ob

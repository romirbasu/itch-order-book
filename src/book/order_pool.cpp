#include "book/order_pool.hpp"

namespace ob {

// TODO(phase 2): nothing to do for new/delete. Phase 6: reserve the slab here.
OrderPool::OrderPool(std::size_t reserve) {}

// TODO(phase 2/6): free storage. Every order should already be back (live_ == 0) because
// books release their orders in their own destructors.
OrderPool::~OrderPool() {}

// TODO(phase 2)
Order* OrderPool::allocate() { return nullptr; }

// TODO(phase 2)
void OrderPool::release(Order* o) noexcept {}

}  // namespace ob

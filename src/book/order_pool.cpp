#include "book/order_pool.hpp"

namespace ob {

OrderPool::OrderPool(std::size_t) {}
OrderPool::~OrderPool() {}
Order* OrderPool::allocate() {
    ++live_;
    return new Order{};
}
void OrderPool::release(Order* o) noexcept {
    --live_;
    delete o;
}

}  // namespace ob

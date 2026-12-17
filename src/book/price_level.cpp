#include "book/order.hpp"

namespace ob {

void PriceLevel::push_back(Order* o) noexcept {
    o->level = this;
    o->next = nullptr;
    o->prev = tail;
    if (tail) tail->next = o; else head = o;
    tail = o;
    total_qty += o->qty;
    ++count;
}

void PriceLevel::erase(Order* o) noexcept {
    if (o->prev) o->prev->next = o->next; else head = o->next;
    if (o->next) o->next->prev = o->prev; else tail = o->prev;
    o->prev = o->next = nullptr;
    total_qty -= o->qty;
    --count;
}

}  // namespace ob

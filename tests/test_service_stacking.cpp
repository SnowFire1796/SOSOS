#include "sosos/service_stacking.hpp"
#include <cassert>
#include <cstdint>

int main() {
    sosos::service::StackingOrder<3U> order;
    uint32_t first = 0U, second = 0U, third = 0U;
    assert(order.acquire(10U, &first));
    assert(order.acquire(20U, &second));
    assert(first < second);
    assert(!order.acquire(10U, &third));
    assert(order.acquire(30U, &third));
    assert(third > second);
    assert(order.count() == 3U);
    assert(!order.acquire(40U, &first));
    assert(order.release(20U));
    assert(!order.release(20U));
    uint32_t replacement = 0U;
    assert(order.acquire(40U, &replacement));
    assert(replacement > third);
    assert(order.order_of(20U) == 0U);
    assert(order.order_of(40U) == replacement);
    assert(order.count() == 3U);
    const uint32_t previous_first = order.order_of(10U);
    uint32_t raised = 0U;
    assert(order.raise(10U, &raised));
    assert(raised > replacement && raised > third && raised > previous_first);
    assert(order.order_of(10U) == raised);
    assert(!order.raise(99U, &raised));
    return 0;
}

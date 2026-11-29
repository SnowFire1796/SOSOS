#include "sosos/buddy_allocator.hpp"
#include "sosos/kernel_heap.hpp"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>

alignas(4096) static uint8_t backing[128U * 4096U];
static uint8_t states[128U];

int main() {
    using sosos::memory::BuddyAllocator;
    BuddyAllocator allocator;
    assert(allocator.initialize(states, backing, 0U, 128U, 7U));
    assert(allocator.add_free_range(0U, 128U));
    assert(allocator.free_pages() == 128U);

    const uint32_t a = allocator.allocate(3U);
    const uint32_t b = allocator.allocate(2U);
    assert(a == 0U && b == 8U);
    assert(allocator.free_pages() == 116U);
    assert(!allocator.release(a + 1U, 3U));
    assert(!allocator.release(a, 2U));
    assert(allocator.release(a, 3U));
    assert(allocator.release(b, 2U));
    assert(allocator.free_pages() == 128U);

    // Fragmented islands cannot satisfy an allocation larger than either.
    BuddyAllocator fragmented;
    uint8_t fragmented_states[128U]{};
    alignas(4096) uint8_t fragmented_backing[128U * 4096U]{};
    assert(fragmented.initialize(fragmented_states, fragmented_backing, 0U, 128U, 7U));
    assert(fragmented.add_free_range(0U, 32U));
    assert(fragmented.add_free_range(64U, 32U));
    assert(fragmented.allocate(6U) == BuddyAllocator::kInvalidPage);
    assert(fragmented.allocate(5U) == 64U);
    assert(fragmented.free_pages() == 32U);

    // Exhaustion and duplicate-free rejection.
    BuddyAllocator exhausted;
    uint8_t exhausted_states[16U]{};
    alignas(4096) uint8_t exhausted_backing[16U * 4096U]{};
    assert(exhausted.initialize(exhausted_states, exhausted_backing, 0U, 16U, 4U));
    assert(exhausted.add_free_range(0U, 16U));
    uint32_t pages[16U]{};
    for (uint32_t i = 0U; i < 16U; ++i) {
        pages[i] = exhausted.allocate(0U);
        assert(pages[i] != BuddyAllocator::kInvalidPage);
    }
    assert(exhausted.allocate(0U) == BuddyAllocator::kInvalidPage);
    assert(exhausted.free_pages() == 0U);
    assert(exhausted.release(pages[7], 0U));
    assert(!exhausted.release(pages[7], 0U));
    assert(exhausted.free_pages() == 1U);

    // The initial kernel heap uses page-sized buddy blocks and validates headers.
    BuddyAllocator heap_allocator;
    uint8_t heap_states[128U]{};
    alignas(4096) uint8_t heap_backing[128U * 4096U]{};
    assert(heap_allocator.initialize(heap_states, heap_backing, 0U, 128U, 7U));
    assert(heap_allocator.add_free_range(0U, 128U));
    sosos::memory::KernelHeap heap;
    assert(heap.initialize(&heap_allocator));
    void* p = heap.allocate(7000U);
    assert(p != nullptr);
    std::memset(p, 0xA5, 7000U);
    assert(!heap.release(nullptr));
    assert(heap.release(p));
    assert(!heap.release(p));
    assert(heap_allocator.free_pages() == 128U);

    std::cout << "PASS: buddy split/coalesce, fragmentation, exhaustion, and kernel heap ownership\n";
}

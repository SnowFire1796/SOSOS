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
    BuddyAllocator overlapping;
    assert(!overlapping.initialize(backing + 128U, backing, 0U, 128U, 7U));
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

    // The live kernel arena must be aligned to its largest supported buddy block.
    BuddyAllocator aligned_arena;
    uint8_t aligned_states[1024U]{};
    alignas(4096) uint8_t aligned_backing[1024U * 4096U]{};
    assert(!aligned_arena.initialize(aligned_states, aligned_backing, 256U, 1024U, 10U));
    assert(aligned_arena.initialize(aligned_states, aligned_backing, 1024U, 1024U, 10U));
    assert(aligned_arena.add_free_range(1024U, 1024U));
    const uint32_t largest_block = aligned_arena.allocate(10U);
    assert(largest_block == 1024U);
    assert(aligned_arena.release(largest_block, 10U));
    assert(aligned_arena.free_pages() == 1024U);

    // The initial kernel heap uses page-sized buddy blocks and validates headers.
    BuddyAllocator heap_allocator;
    uint8_t heap_states[128U]{};
    alignas(4096) uint8_t heap_backing[128U * 4096U]{};
    assert(heap_allocator.initialize(heap_states, heap_backing, 0U, 128U, 7U));
    assert(heap_allocator.add_free_range(0U, 128U));
    sosos::memory::KernelHeap heap;
    assert(heap.initialize(&heap_allocator));

    // Small-object slab classes share pages and return fully empty slabs to
    // the buddy allocator. Every returned object remains 16-byte aligned.
    void* tiny[130U]{};
    for (uint32_t i = 0U; i < 130U; ++i) {
        tiny[i] = heap.allocate(16U);
        assert(tiny[i] != nullptr);
        assert((reinterpret_cast<uintptr_t>(tiny[i]) & 0x0FU) == 0U);
        std::memset(tiny[i], static_cast<int>(i & 0xFFU), 16U);
    }
    assert(heap_allocator.free_pages() == 126U);
    assert(!heap.release(static_cast<uint8_t*>(tiny[0]) + 1U));
    for (void* object : tiny) assert(heap.release(object));
    assert(!heap.release(tiny[0]));
    assert(heap_allocator.free_pages() == 128U);

    const uint64_t slab_sizes[7U] = {16U, 48U, 96U, 192U, 384U, 768U, 1536U};
    void* class_objects[7U]{};
    for (uint32_t i = 0U; i < 7U; ++i) {
        class_objects[i] = heap.allocate(slab_sizes[i]);
        assert(class_objects[i] != nullptr);
        assert((reinterpret_cast<uintptr_t>(class_objects[i]) & 0x0FU) == 0U);
        std::memset(class_objects[i], 0x5A, static_cast<size_t>(slab_sizes[i]));
    }
    assert(heap_allocator.free_pages() == 121U);
    for (void* object : class_objects) assert(heap.release(object));
    assert(heap_allocator.free_pages() == 128U);

    // Requests above the largest slab class still use checked buddy blocks.
    void* just_above_slab = heap.allocate(2049U);
    assert(just_above_slab != nullptr);
    assert((reinterpret_cast<uintptr_t>(just_above_slab) & 0x0FU) == 0U);
    assert(heap.release(just_above_slab));
    assert(heap_allocator.free_pages() == 128U);

    void* p = heap.allocate(7000U);
    assert(p != nullptr);
    assert((reinterpret_cast<uintptr_t>(p) & 0x0FU) == 0U);
    std::memset(p, 0xA5, 7000U);
    assert(!heap.release(nullptr));
    assert(!heap.release(static_cast<uint8_t*>(p) + 1U));
    auto* heap_header = static_cast<uint64_t*>(p) - 4;
    const uint64_t saved_magic = heap_header[0];
    heap_header[0] = 0U;
    assert(!heap.release(p));
    heap_header[0] = saved_magic;
    assert(heap.release(p));
    assert(!heap.release(p));
    assert(heap_allocator.free_pages() == 128U);

    // The slab metadata cap is fail-safe: after 64 slab pages are full, a
    // further small request falls back to a checked buddy allocation.
    BuddyAllocator slab_cap_allocator;
    uint8_t slab_cap_states[128U]{};
    alignas(4096) uint8_t slab_cap_backing[128U * 4096U]{};
    assert(slab_cap_allocator.initialize(slab_cap_states, slab_cap_backing, 0U, 128U, 7U));
    assert(slab_cap_allocator.add_free_range(0U, 128U));
    sosos::memory::KernelHeap slab_cap_heap;
    assert(slab_cap_heap.initialize(&slab_cap_allocator));
    void* slab_capacity_objects[64U * 127U + 1U]{};
    for (uint32_t i = 0U; i < 64U * 127U + 1U; ++i) {
        slab_capacity_objects[i] = slab_cap_heap.allocate(16U);
        assert(slab_capacity_objects[i] != nullptr);
    }
    assert(slab_cap_allocator.free_pages() == 63U);
    for (void* object : slab_capacity_objects) assert(slab_cap_heap.release(object));
    assert(slab_cap_allocator.free_pages() == 128U);

    // Hostile metadata fault injection: a corrupted tail marker must not
    // release the block. Restore it and verify the valid free still succeeds.
    BuddyAllocator injected;
    uint8_t injected_states[16U]{};
    alignas(4096) uint8_t injected_backing[16U * 4096U]{};
    assert(injected.initialize(injected_states, injected_backing, 0U, 16U, 4U));
    assert(injected.add_free_range(0U, 16U));
    const uint32_t block = injected.allocate(2U);
    assert(block == 0U);
    injected_states[1U] = 0U;
    assert(!injected.release(block, 2U));
    injected_states[1U] = 0xC0U;
    assert(injected.release(block, 2U));

    // Invalid ranges and partial overlap are rejected atomically.
    assert(!injected.add_free_range(15U, 2U));
    assert(!injected.add_free_range(0U, 1U));
    assert(!injected.add_free_range(0U, 0U));
    assert(injected.page_address(16U) == nullptr);
    assert(injected.allocate(5U) == BuddyAllocator::kInvalidPage);

    // Deterministic randomized allocation/free model. Every allocated page is
    // unique, free-page accounting matches the reference bitmap, and all
    // allocations are returned at the end.
    BuddyAllocator stress;
    uint8_t stress_states[256U]{};
    alignas(4096) uint8_t stress_backing[256U * 4096U]{};
    assert(stress.initialize(stress_states, stress_backing, 0U, 256U, 8U));
    assert(stress.add_free_range(0U, 256U));
    struct Allocation { uint32_t page; uint8_t order; bool live; };
    Allocation allocations[512U]{};
    uint32_t random = 0xC001D00DU;
    uint32_t live_pages = 0U;
    for (uint32_t step = 0U; step < 12000U; ++step) {
        random ^= random << 13U; random ^= random >> 17U; random ^= random << 5U;
        const uint32_t slot = (random >> 8U) % 512U;
        if (allocations[slot].live) {
            assert(stress.release(allocations[slot].page, allocations[slot].order));
            live_pages -= 1U << allocations[slot].order;
            allocations[slot].live = false;
        } else {
            const uint8_t order = static_cast<uint8_t>((random >> 4U) % 5U);
            const uint32_t page = stress.allocate(order);
            if (page != BuddyAllocator::kInvalidPage) {
                assert((page & ((1U << order) - 1U)) == 0U);
                for (const auto& existing : allocations) {
                    if (!existing.live) continue;
                    const uint32_t a_end = page + (1U << order);
                    const uint32_t b_end = existing.page + (1U << existing.order);
                    assert(a_end <= existing.page || b_end <= page);
                }
                allocations[slot] = {page, order, true};
                live_pages += 1U << order;
            }
        }
        assert(stress.free_pages() + live_pages == 256U);
    }
    for (auto& allocation : allocations) {
        if (allocation.live) {
            assert(stress.release(allocation.page, allocation.order));
            allocation.live = false;
        }
    }
    assert(stress.free_pages() == 256U);

    std::cout << "PASS: buddy split/coalesce, fragmentation, exhaustion, metadata fault injection, randomized stress, aligned arena, slab classes/capacity fallback, non-overlapping metadata, and kernel heap ownership\n";
}

#ifndef SOSOS_KERNEL_HEAP_HPP
#define SOSOS_KERNEL_HEAP_HPP
#include <stdint.h>
#include "sosos/buddy_allocator.hpp"

namespace sosos::memory {

// Initial page-granular kernel heap. It deliberately favors simple ownership
// and corruption detection over small-object efficiency; slab classes can be
// layered on top once the allocator is integrated with the PMM.
class KernelHeap {
public:
    bool initialize(BuddyAllocator* allocator) noexcept {
        if (allocator == nullptr || allocator->free_pages() == 0U) return false;
        allocator_ = allocator;
        return true;
    }

    void* allocate(uint64_t bytes) noexcept {
        if (allocator_ == nullptr || bytes == 0U ||
            bytes > UINT64_MAX - sizeof(Header) - (BuddyAllocator::kPageSize - 1U)) return nullptr;
        const uint64_t pages =
            (bytes + sizeof(Header) + BuddyAllocator::kPageSize - 1U) /
            BuddyAllocator::kPageSize;
        uint8_t order = 0U;
        uint64_t capacity = 1U;
        while (capacity < pages && order < BuddyAllocator::kMaximumOrder) {
            capacity <<= 1U;
            ++order;
        }
        if (capacity < pages) return nullptr;
        const uint32_t page = allocator_->allocate(order);
        if (page == BuddyAllocator::kInvalidPage) return nullptr;
        auto* base = allocator_->page_address(page);
        if (base == nullptr) {
            (void)allocator_->release(page, order);
            return nullptr;
        }
        auto* header = reinterpret_cast<Header*>(base);
        header->magic = kMagic;
        header->page = page;
        header->order = order;
        header->reserved[0] = 0U;
        header->reserved[1] = 0U;
        header->reserved[2] = 0U;
        header->check = kMagic ^ page ^ order ^
                        reinterpret_cast<uint64_t>(base + sizeof(Header));
        return base + sizeof(Header);
    }

    bool release(void* pointer) noexcept {
        if (allocator_ == nullptr || pointer == nullptr) return false;
        if (!allocator_->contains_address(pointer)) return false;
        const uintptr_t user_address = reinterpret_cast<uintptr_t>(pointer);
        const uintptr_t arena_begin = reinterpret_cast<uintptr_t>(
            allocator_->page_address(allocator_->first_page()));
        if (user_address < arena_begin + sizeof(Header)) return false;
        const uintptr_t base_address = user_address - sizeof(Header);
        const uintptr_t offset = base_address - arena_begin;
        if ((offset % BuddyAllocator::kPageSize) != 0U) return false;
        auto* base = reinterpret_cast<uint8_t*>(base_address);
        auto* header = reinterpret_cast<Header*>(base);
        if (header->magic != kMagic ||
            header->check != (kMagic ^ header->page ^ header->order ^
                              static_cast<uint64_t>(user_address)) ||
            allocator_->page_address(header->page) != base) return false;
        const uint32_t page = header->page;
        const uint8_t order = header->order;
        return allocator_->release(page, order);
    }

private:
    struct alignas(16) Header {
        uint64_t magic;
        uint64_t check;
        uint32_t page;
        uint8_t order;
        uint8_t reserved[3];
    };
    static constexpr uint64_t kMagic = 0x534F534F53484541ULL;
    BuddyAllocator* allocator_ = nullptr;
};
}
#endif

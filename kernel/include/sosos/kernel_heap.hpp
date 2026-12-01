#ifndef SOSOS_KERNEL_HEAP_HPP
#define SOSOS_KERNEL_HEAP_HPP
#include <stdint.h>
#include "sosos/buddy_allocator.hpp"

namespace sosos::memory {

// Small allocations are tracked in-page: every slab carries its own bitmap
// and intrusive class-list links. The heap therefore has no separate fixed
// slab-descriptor table whose exhaustion can strand otherwise free pages.
class KernelHeap {
public:
    bool initialize(BuddyAllocator* allocator) noexcept {
        if (allocator_ != nullptr || allocator == nullptr ||
            allocator->free_pages() == 0U) return false;
        allocator_ = allocator;
        for (uint32_t i = 0U; i < kSlabClassCount; ++i)
            slab_heads_[i] = BuddyAllocator::kInvalidPage;
        return true;
    }

    void* allocate(uint64_t bytes) noexcept {
        if (allocator_ == nullptr || bytes == 0U) return nullptr;
        if (bytes <= kSlabSizes[kSlabClassCount - 1U]) {
            void* small = allocate_slab(bytes);
            if (small != nullptr) return small;
        }
        return allocate_large(bytes);
    }

    bool release(void* pointer) noexcept {
        if (allocator_ == nullptr || pointer == nullptr ||
            !allocator_->contains_address(pointer)) return false;
        const uintptr_t address = reinterpret_cast<uintptr_t>(pointer);
        const uintptr_t arena_begin = reinterpret_cast<uintptr_t>(
            allocator_->page_address(allocator_->first_page()));
        if (address < arena_begin) return false;
        const uintptr_t relative = address - arena_begin;
        const uint64_t page_offset = relative / BuddyAllocator::kPageSize;
        if (page_offset >= static_cast<uint64_t>(
                allocator_->end_page() - allocator_->first_page())) return false;
        const uint32_t page = allocator_->first_page() +
                              static_cast<uint32_t>(page_offset);
        uint8_t* base = allocator_->page_address(page);
        if (base == nullptr) return false;
        auto* slab = reinterpret_cast<SlabHeader*>(base);
        if (slab->magic == kSlabMagic)
            return release_slab(address, page, base, *slab);
        return release_large(address);
    }

private:
    static constexpr uint8_t kSlabClassCount = 7U;
    static constexpr uint16_t kSlabSizes[kSlabClassCount] = {
        32U, 64U, 128U, 256U, 512U, 1024U, 2048U
    };

    struct alignas(16) SlabHeader {
        uint64_t magic;
        uint32_t next_page;
        uint32_t previous_page;
        uint16_t block_size;
        uint16_t block_count;
        uint16_t free_count;
        uint8_t class_index;
        uint8_t reserved;
        uint64_t allocated[2];
    };
    static_assert(sizeof(SlabHeader) == 48U);

    struct alignas(16) Header {
        uint64_t magic;
        uint64_t check;
        uint32_t page;
        uint8_t order;
        uint8_t reserved[3];
    };
    static_assert(sizeof(Header) == 32U);
    static_assert(alignof(Header) == 16U);

    static constexpr uint64_t kMagic = 0x534F534F53484541ULL;
    static constexpr uint64_t kSlabMagic = 0x534F534F534C4142ULL;
    BuddyAllocator* allocator_ = nullptr;
    uint32_t slab_heads_[kSlabClassCount]{};

    uint8_t slab_class_for(uint64_t bytes) const noexcept {
        for (uint8_t i = 0U; i < kSlabClassCount; ++i)
            if (bytes <= kSlabSizes[i]) return i;
        return UINT8_MAX;
    }

    bool valid_slab(const SlabHeader& slab, uint32_t page,
                    uint8_t class_index) const noexcept {
        if (class_index >= kSlabClassCount || slab.magic != kSlabMagic ||
            slab.class_index != class_index ||
            slab.block_size != kSlabSizes[class_index] ||
            slab.block_count != (BuddyAllocator::kPageSize - sizeof(SlabHeader)) /
                                slab.block_size ||
            slab.free_count > slab.block_count ||
            (slab.next_page != BuddyAllocator::kInvalidPage &&
             !allocator_->contains(slab.next_page)) ||
            (slab.previous_page != BuddyAllocator::kInvalidPage &&
             !allocator_->contains(slab.previous_page)) ||
            !allocator_->is_allocated(page, 0U)) return false;
        uint32_t allocated_count = 0U;
        for (uint32_t slot = 0U; slot < 128U; ++slot) {
            const bool allocated = (slab.allocated[slot / 64U] &
                                    (1ULL << (slot % 64U))) != 0U;
            if (slot < slab.block_count) {
                if (allocated) ++allocated_count;
            } else if (allocated) {
                return false;
            }
        }
        return allocated_count + slab.free_count == slab.block_count;
    }

    void* allocate_slab(uint64_t bytes) noexcept {
        const uint8_t class_index = slab_class_for(bytes);
        if (class_index >= kSlabClassCount) return nullptr;

        uint32_t page = slab_heads_[class_index];
        uint32_t visited = 0U;
        const uint32_t page_limit = allocator_->end_page() -
                                    allocator_->first_page();
        while (page != BuddyAllocator::kInvalidPage) {
            if (visited++ >= page_limit) return nullptr;
            uint8_t* base = allocator_->page_address(page);
            if (base == nullptr) return nullptr;
            auto* slab = reinterpret_cast<SlabHeader*>(base);
            if (!valid_slab(*slab, page, class_index)) return nullptr;
            if (slab->free_count != 0U) return allocate_slab_slot(base, *slab);
            page = slab->next_page;
        }

        page = allocator_->allocate(0U);
        if (page == BuddyAllocator::kInvalidPage) return nullptr;
        uint8_t* base = allocator_->page_address(page);
        if (base == nullptr) {
            (void)allocator_->release(page, 0U);
            return nullptr;
        }

        auto* slab = reinterpret_cast<SlabHeader*>(base);
        *slab = {};
        slab->magic = kSlabMagic;
        slab->next_page = slab_heads_[class_index];
        slab->previous_page = BuddyAllocator::kInvalidPage;
        slab->block_size = kSlabSizes[class_index];
        slab->block_count = static_cast<uint16_t>(
            (BuddyAllocator::kPageSize - sizeof(SlabHeader)) /
            slab->block_size);
        slab->free_count = slab->block_count;
        slab->class_index = class_index;
        if (slab->next_page != BuddyAllocator::kInvalidPage) {
            auto* previous = reinterpret_cast<SlabHeader*>(
                allocator_->page_address(slab->next_page));
            if (previous == nullptr ||
                !valid_slab(*previous, slab->next_page, class_index)) {
                (void)allocator_->release(page, 0U);
                return nullptr;
            }
            previous->previous_page = page;
        }
        slab_heads_[class_index] = page;
        return allocate_slab_slot(base, *slab);
    }

    void* allocate_slab_slot(uint8_t* base, SlabHeader& slab) noexcept {
        if (slab.free_count == 0U || slab.free_count > slab.block_count)
            return nullptr;
        for (uint32_t slot = 0U; slot < slab.block_count; ++slot) {
            const uint32_t word = slot / 64U;
            const uint32_t bit = slot % 64U;
            const uint64_t mask = 1ULL << bit;
            if ((slab.allocated[word] & mask) == 0U) {
                slab.allocated[word] |= mask;
                --slab.free_count;
                return base + sizeof(SlabHeader) + slot * slab.block_size;
            }
        }
        return nullptr;
    }

    bool release_slab(uintptr_t user_address, uint32_t page, uint8_t* base,
                      SlabHeader& slab) noexcept {
        if (slab.class_index >= kSlabClassCount ||
            !valid_slab(slab, page, slab.class_index)) return false;
        const uintptr_t begin = reinterpret_cast<uintptr_t>(base);
        const uintptr_t offset = user_address - begin;
        if (offset < sizeof(SlabHeader)) return false;
        const uintptr_t slot_offset = offset - sizeof(SlabHeader);
        if ((slot_offset % slab.block_size) != 0U) return false;
        const uint32_t slot = static_cast<uint32_t>(slot_offset / slab.block_size);
        if (slot >= slab.block_count) return false;

        const uint32_t word = slot / 64U;
        const uint32_t bit = slot % 64U;
        const uint64_t mask = 1ULL << bit;
        if ((slab.allocated[word] & mask) == 0U) return false;
        slab.allocated[word] &= ~mask;
        ++slab.free_count;
        if (slab.free_count != slab.block_count) return true;

        const uint8_t class_index = slab.class_index;
        const uint32_t previous_page = slab.previous_page;
        const uint32_t next_page = slab.next_page;
        SlabHeader* previous = nullptr;
        SlabHeader* next = nullptr;
        if (previous_page == BuddyAllocator::kInvalidPage) {
            if (slab_heads_[class_index] != page) {
                slab.allocated[word] |= mask;
                --slab.free_count;
                return false;
            }
        } else {
            auto* previous_base = allocator_->page_address(previous_page);
            if (previous_base == nullptr) {
                slab.allocated[word] |= mask;
                --slab.free_count;
                return false;
            }
            previous = reinterpret_cast<SlabHeader*>(previous_base);
            if (!valid_slab(*previous, previous_page, class_index) ||
                previous->next_page != page) {
                slab.allocated[word] |= mask;
                --slab.free_count;
                return false;
            }
        }
        if (next_page != BuddyAllocator::kInvalidPage) {
            auto* next_base = allocator_->page_address(next_page);
            if (next_base == nullptr) {
                slab.allocated[word] |= mask;
                --slab.free_count;
                return false;
            }
            next = reinterpret_cast<SlabHeader*>(next_base);
            if (!valid_slab(*next, next_page, class_index) ||
                next->previous_page != page) {
                slab.allocated[word] |= mask;
                --slab.free_count;
                return false;
            }
        }

        if (!allocator_->release(page, 0U)) {
            slab.allocated[word] |= mask;
            --slab.free_count;
            return false;
        }
        if (previous != nullptr) previous->next_page = next_page;
        else slab_heads_[class_index] = next_page;
        if (next != nullptr) next->previous_page = previous_page;
        return true;
    }

    void* allocate_large(uint64_t bytes) noexcept {
        if (bytes > UINT64_MAX - sizeof(Header) -
                    (BuddyAllocator::kPageSize - 1U)) return nullptr;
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

    bool release_large(uintptr_t user_address) noexcept {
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
        return allocator_->release(header->page, header->order);
    }
};
}
#endif

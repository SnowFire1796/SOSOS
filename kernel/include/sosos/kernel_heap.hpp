#ifndef SOSOS_KERNEL_HEAP_HPP
#define SOSOS_KERNEL_HEAP_HPP
#include <stdint.h>
#include "sosos/buddy_allocator.hpp"

namespace sosos::memory {

// Buddy-backed kernel heap with fixed-size slab classes for small objects.
// Larger requests retain page-granular buddy blocks. The metadata is bounded
// and embedded in the heap object, so the allocator never allocates to manage
// its own bookkeeping.
class KernelHeap {
public:
    bool initialize(BuddyAllocator* allocator) noexcept {
        if (allocator_ != nullptr || allocator == nullptr || allocator->free_pages() == 0U) return false;
        allocator_ = allocator;
        for (uint32_t i = 0U; i < kMaximumSlabPages; ++i) slabs_[i].used = false;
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
        const uintptr_t user_address = reinterpret_cast<uintptr_t>(pointer);

        for (uint32_t i = 0U; i < kMaximumSlabPages; ++i) {
            SlabPage& slab = slabs_[i];
            if (!slab.used) continue;
            uint8_t* page = allocator_->page_address(slab.page);
            if (page == nullptr || slab.class_index >= kSlabClassCount ||
                slab.block_size != kSlabSizes[slab.class_index] ||
                slab.block_count != (BuddyAllocator::kPageSize - sizeof(SlabHeader)) /
                                    slab.block_size ||
                slab.free_count > slab.block_count) return false;
            const uintptr_t begin = reinterpret_cast<uintptr_t>(page);
            if (user_address < begin ||
                user_address - begin >= BuddyAllocator::kPageSize) continue;
            const auto* header = reinterpret_cast<const SlabHeader*>(page);
            if (header->magic != kSlabMagic || header->page != slab.page ||
                header->class_index != slab.class_index) return false;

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
            if (slab.free_count == slab.block_count) {
                auto* mutable_header = reinterpret_cast<SlabHeader*>(page);
                mutable_header->magic = 0U;
                if (!allocator_->release(slab.page, 0U)) {
                    mutable_header->magic = kSlabMagic;
                    slab.allocated[word] |= mask;
                    --slab.free_count;
                    return false;
                }
                slab.used = false;
            }
            return true;
        }

        return release_large(pointer, user_address);
    }

private:
    static constexpr uint8_t kSlabClassCount = 7U;
    static constexpr uint32_t kMaximumSlabPages = 64U;
    static constexpr uint16_t kSlabSizes[kSlabClassCount] = {
        32U, 64U, 128U, 256U, 512U, 1024U, 2048U
    };

    struct SlabHeader {
        uint64_t magic;
        uint32_t page;
        uint8_t class_index;
        uint8_t reserved[3];
    };
    static_assert(sizeof(SlabHeader) == 16U);

    struct SlabPage {
        uint32_t page;
        uint16_t block_size;
        uint16_t block_count;
        uint16_t free_count;
        uint8_t class_index;
        bool used;
        uint64_t allocated[2];
    };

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
    SlabPage slabs_[kMaximumSlabPages]{};

    uint8_t slab_class_for(uint64_t bytes) const noexcept {
        for (uint8_t i = 0U; i < kSlabClassCount; ++i)
            if (bytes <= kSlabSizes[i]) return i;
        return UINT8_MAX;
    }

    void* allocate_slab(uint64_t bytes) noexcept {
        const uint8_t class_index = slab_class_for(bytes);
        if (class_index >= kSlabClassCount) return nullptr;
        SlabPage* selected = nullptr;
        for (uint32_t i = 0U; i < kMaximumSlabPages; ++i) {
            if (slabs_[i].used && slabs_[i].class_index == class_index &&
                slabs_[i].free_count != 0U) {
                selected = &slabs_[i];
                break;
            }
        }
        if (selected == nullptr) {
            for (uint32_t i = 0U; i < kMaximumSlabPages; ++i) {
                if (!slabs_[i].used) { selected = &slabs_[i]; break; }
            }
            if (selected == nullptr) return nullptr;
            const uint32_t page = allocator_->allocate(0U);
            if (page == BuddyAllocator::kInvalidPage) return nullptr;
            if (allocator_->page_address(page) == nullptr) {
                (void)allocator_->release(page, 0U);
                return nullptr;
            }
            *selected = {};
            selected->page = page;
            selected->block_size = kSlabSizes[class_index];
            selected->block_count = static_cast<uint16_t>(
                (BuddyAllocator::kPageSize - sizeof(SlabHeader)) /
                selected->block_size);
            selected->free_count = selected->block_count;
            selected->class_index = class_index;
            selected->used = true;
            auto* header = reinterpret_cast<SlabHeader*>(allocator_->page_address(page));
            header->magic = kSlabMagic;
            header->page = page;
            header->class_index = class_index;
            header->reserved[0] = 0U;
            header->reserved[1] = 0U;
            header->reserved[2] = 0U;
        }

        uint8_t* base = allocator_->page_address(selected->page);
        if (base == nullptr ||
            selected->block_size != kSlabSizes[class_index] ||
            selected->block_count !=
                (BuddyAllocator::kPageSize - sizeof(SlabHeader)) / selected->block_size ||
            selected->free_count == 0U || selected->free_count > selected->block_count)
            return nullptr;
        const auto* header = reinterpret_cast<const SlabHeader*>(base);
        if (header->magic != kSlabMagic || header->page != selected->page ||
            header->class_index != class_index) return nullptr;
        for (uint32_t slot = 0U; slot < selected->block_count; ++slot) {
            const uint32_t word = slot / 64U;
            const uint32_t bit = slot % 64U;
            const uint64_t mask = 1ULL << bit;
            if ((selected->allocated[word] & mask) == 0U) {
                selected->allocated[word] |= mask;
                --selected->free_count;
                return base + sizeof(SlabHeader) + slot * selected->block_size;
            }
        }
        return nullptr;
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

    bool release_large(void* pointer, uintptr_t user_address) noexcept {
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

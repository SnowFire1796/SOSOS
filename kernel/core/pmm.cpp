#include "sosos/kernel.hpp"
#include "sosos/pmm_ranges.hpp"

namespace sosos {
namespace {
constexpr uint64_t kMaxPhysical = memory::kPhysicalLimit;
constexpr uint64_t kPageCount = kMaxPhysical / memory::kPageSize;
constexpr uint64_t kBitmapBytes = kPageCount / 8U;

alignas(4096) uint8_t bitmap[kBitmapBytes];
alignas(4096) uint8_t allocation_bitmap[kBitmapBytes];
uint64_t free_count = 0;

void set_used(uint64_t page) noexcept {
    bitmap[page >> 3U] |= static_cast<uint8_t>(1U << (page & 7U));
}
void set_free(uint64_t page) noexcept {
    bitmap[page >> 3U] &= static_cast<uint8_t>(~(1U << (page & 7U)));
}
bool used(uint64_t page) noexcept {
    return (bitmap[page >> 3U] & static_cast<uint8_t>(1U << (page & 7U))) != 0U;
}
void set_allocated(uint64_t page) noexcept {
    allocation_bitmap[page >> 3U] |= static_cast<uint8_t>(1U << (page & 7U));
}
void clear_allocated(uint64_t page) noexcept {
    allocation_bitmap[page >> 3U] &= static_cast<uint8_t>(~(1U << (page & 7U)));
}
bool allocated(uint64_t page) noexcept {
    return (allocation_bitmap[page >> 3U] & static_cast<uint8_t>(1U << (page & 7U))) != 0U;
}

void reserve_range(uint64_t base, uint64_t length) noexcept {
    const memory::PageRange range = memory::reserved_pages(base, length);
    for (uint64_t page = range.first; page < range.end; ++page) {
        if (!used(page)) {
            set_used(page);
            --free_count;
        }
    }
}

void release_usable_range(uint64_t base, uint64_t length) noexcept {
    const memory::PageRange range = memory::fully_covered_pages(base, length);
    for (uint64_t page = range.first; page < range.end; ++page) {
        if (used(page)) {
            set_free(page);
            ++free_count;
        }
    }
}
}

void pmm_init(const BootInfoV1& info) noexcept {
    for (uint64_t i = 0; i < kBitmapBytes; ++i) {
        bitmap[i] = 0xFFU;
        allocation_bitmap[i] = 0U;
    }
    free_count = 0U;

    const auto* entries = reinterpret_cast<const E820Entry*>(info.memory_map_address);

    // First admit only complete pages covered by usable E820 entries.
    for (uint32_t i = 0; i < info.memory_map_count; ++i) {
        const E820Entry& entry = entries[i];
        if (entry.type == 1U && (entry.attributes & 1U) != 0U) {
            release_usable_range(entry.base, entry.length);
        }
    }

    // Reserved, disabled, and unknown E820 regions always win over overlaps.
    for (uint32_t i = 0; i < info.memory_map_count; ++i) {
        const E820Entry& entry = entries[i];
        if (entry.type != 1U || (entry.attributes & 1U) == 0U) {
            reserve_range(entry.base, entry.length);
        }
    }

    // Keep all bootstrap-owned physical memory unavailable to the allocator.
    reserve_range(0U, 0x100000U);
    reserve_range(info.kernel_physical_base, info.kernel_size);
    reserve_range(0x5000U, 0x1000U);
    reserve_range(info.memory_map_address,
                  static_cast<uint64_t>(info.memory_map_count) * sizeof(E820Entry));
    reserve_range(0x8000U, 0x88000U);
    reserve_range(0x90000U, 0x3000U);
}

uint64_t pmm_alloc_page() noexcept {
    if (free_count == 0U) return 0U;
    for (uint64_t page = 256U; page < kPageCount; ++page) {
        if (!used(page)) {
            set_used(page);
            set_allocated(page);
            --free_count;
            return page * memory::kPageSize;
        }
    }
    return 0U;
}

bool pmm_free_page(uint64_t address) noexcept {
    if ((address & (memory::kPageSize - 1U)) != 0U ||
        address < 0x100000U || address >= kMaxPhysical) {
        return false;
    }
    const uint64_t page = address / memory::kPageSize;
    if (!used(page) || !allocated(page)) return false;
    clear_allocated(page);
    set_free(page);
    ++free_count;
    return true;
}

uint64_t pmm_free_pages() noexcept {
    return free_count;
}
}

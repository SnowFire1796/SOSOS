#include "sosos/kernel.hpp"
namespace sosos {
namespace {
constexpr uint64_t kPageSize = 4096;
constexpr uint64_t kMaxPhysical = 4ULL * 1024ULL * 1024ULL * 1024ULL;
constexpr uint64_t kPageCount = kMaxPhysical / kPageSize;
constexpr uint64_t kBitmapBytes = kPageCount / 8;
alignas(4096) uint8_t bitmap[kBitmapBytes];
alignas(4096) uint8_t allocation_bitmap[kBitmapBytes];
uint64_t free_count = 0;
void set_used(uint64_t page) noexcept { bitmap[page >> 3U] |= static_cast<uint8_t>(1U << (page & 7U)); }
void set_free(uint64_t page) noexcept { bitmap[page >> 3U] &= static_cast<uint8_t>(~(1U << (page & 7U))); }
bool used(uint64_t page) noexcept { return (bitmap[page >> 3U] & static_cast<uint8_t>(1U << (page & 7U))) != 0U; }
void set_allocated(uint64_t page) noexcept { allocation_bitmap[page >> 3U] |= static_cast<uint8_t>(1U << (page & 7U)); }
void clear_allocated(uint64_t page) noexcept { allocation_bitmap[page >> 3U] &= static_cast<uint8_t>(~(1U << (page & 7U))); }
bool allocated(uint64_t page) noexcept { return (allocation_bitmap[page >> 3U] & static_cast<uint8_t>(1U << (page & 7U))) != 0U; }
void reserve_range(uint64_t base, uint64_t length) noexcept {
    if (length == 0U || base >= kMaxPhysical) return;
    uint64_t end = base + length;
    if (end < base || end > kMaxPhysical) end = kMaxPhysical;
    const uint64_t first = base / kPageSize;
    const uint64_t last = (end + kPageSize - 1U) / kPageSize;
    for (uint64_t p = first; p < last && p < kPageCount; ++p)
        if (!used(p)) { set_used(p); if (free_count) --free_count; }
}
}
void pmm_init(const BootInfoV1& info) noexcept {
    for (uint64_t i = 0; i < kBitmapBytes; ++i) { bitmap[i] = 0xFFU; allocation_bitmap[i] = 0; }
    free_count = 0;
    const auto* entries = reinterpret_cast<const E820Entry*>(info.memory_map_address);
    for (uint32_t i = 0; i < info.memory_map_count; ++i) {
        const E820Entry& e = entries[i];
        if (e.type != 1U || (e.attributes & 1U) == 0U || e.length == 0U || e.base >= kMaxPhysical) continue;
        uint64_t end = e.base + e.length;
        if (end < e.base || end > kMaxPhysical) end = kMaxPhysical;
        const uint64_t first = (e.base + kPageSize - 1U) / kPageSize;
        const uint64_t last = end / kPageSize;
        for (uint64_t p = first; p < last; ++p) if (used(p)) { set_free(p); ++free_count; }
    }
    reserve_range(0, 0x100000);
    reserve_range(info.kernel_physical_base, info.kernel_size);
    reserve_range(0x5000, 0x1000);
    reserve_range(info.memory_map_address, static_cast<uint64_t>(info.memory_map_count) * sizeof(E820Entry));
    reserve_range(0x8000, 0x88000);
    reserve_range(0x90000, 0x3000);
}
uint64_t pmm_alloc_page() noexcept {
    if (free_count == 0U) return 0;
    for (uint64_t p = 256; p < kPageCount; ++p)
        if (!used(p)) { set_used(p); set_allocated(p); --free_count; return p * kPageSize; }
    return 0;
}
bool pmm_free_page(uint64_t address) noexcept {
    if ((address & (kPageSize - 1U)) != 0U || address < 0x100000U || address >= kMaxPhysical) return false;
    const uint64_t p = address / kPageSize;
    if (!used(p) || !allocated(p)) return false;
    clear_allocated(p); set_free(p); ++free_count; return true;
}
uint64_t pmm_free_pages() noexcept { return free_count; }
}

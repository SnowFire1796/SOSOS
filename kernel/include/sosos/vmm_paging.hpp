#ifndef SOSOS_VMM_PAGING_HPP
#define SOSOS_VMM_PAGING_HPP

#include <stdint.h>

namespace sosos::vmm {
inline constexpr uint64_t kPageSize = 4096U;
inline constexpr uint64_t kLargePageSize = 2ULL * 1024ULL * 1024ULL;
inline constexpr uint64_t kLowCanonicalLimit = 0x0000008000000000ULL;
inline constexpr uint64_t kPhysicalAddressMask = 0x000FFFFFFFFFF000ULL;
inline constexpr uint64_t kLargePageAddressMask = 0x000FFFFFFFE00000ULL;

inline constexpr uint64_t kPresent = 1ULL << 0U;
inline constexpr uint64_t kWritable = 1ULL << 1U;
inline constexpr uint64_t kUser = 1ULL << 2U;
inline constexpr uint64_t kWriteThrough = 1ULL << 3U;
inline constexpr uint64_t kCacheDisable = 1ULL << 4U;
inline constexpr uint64_t kAccessed = 1ULL << 5U;
inline constexpr uint64_t kDirty = 1ULL << 6U;
inline constexpr uint64_t kLargePage = 1ULL << 7U;
inline constexpr uint64_t kGlobal = 1ULL << 8U;
inline constexpr uint64_t kSoftwareFlags = 7ULL << 9U;
inline constexpr uint64_t kLargePagePat = 1ULL << 12U;
inline constexpr uint64_t kPagePat = 1ULL << 7U;
inline constexpr uint64_t kNoExecute = 1ULL << 63U;

inline constexpr uint64_t kPermissionMask = kWritable | kUser | kGlobal | kNoExecute;
inline constexpr uint64_t kLargeLeafFlags =
    kPresent | kWritable | kUser | kWriteThrough | kCacheDisable |
    kAccessed | kDirty | kGlobal | kSoftwareFlags | kNoExecute;

constexpr bool valid_virtual_address(uint64_t address) noexcept {
    return address < kLowCanonicalLimit;
}

constexpr bool valid_permissions(uint64_t permissions) noexcept {
    return (permissions & ~kPermissionMask) == 0U &&
           ((permissions & kWritable) == 0U || (permissions & kNoExecute) != 0U);
}

constexpr uint64_t make_page_entry(uint64_t physical_address,
                                   uint64_t permissions) noexcept {
    if ((physical_address & (kPageSize - 1U)) != 0U ||
        (physical_address & ~kPhysicalAddressMask) != 0U ||
        !valid_permissions(permissions)) {
        return 0U;
    }
    return physical_address | kPresent | permissions;
}

constexpr uint64_t split_large_page_entry(uint64_t large_entry,
                                          uint64_t page_index) noexcept {
    if ((large_entry & (kPresent | kLargePage)) != (kPresent | kLargePage) ||
        page_index >= 512U) {
        return 0U;
    }
    const uint64_t base = large_entry & kLargePageAddressMask;
    const uint64_t flags = large_entry & kLargeLeafFlags;
    const uint64_t pat = (large_entry & kLargePagePat) != 0U ? kPagePat : 0U;
    return base + page_index * kPageSize | flags | pat;
}

constexpr uint16_t pml4_index(uint64_t address) noexcept {
    return static_cast<uint16_t>((address >> 39U) & 0x1FFU);
}
constexpr uint16_t pdpt_index(uint64_t address) noexcept {
    return static_cast<uint16_t>((address >> 30U) & 0x1FFU);
}
constexpr uint16_t pd_index(uint64_t address) noexcept {
    return static_cast<uint16_t>((address >> 21U) & 0x1FFU);
}
constexpr uint16_t pt_index(uint64_t address) noexcept {
    return static_cast<uint16_t>((address >> 12U) & 0x1FFU);
}
}

#endif

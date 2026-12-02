#ifndef SOSOS_PMM_RANGES_HPP
#define SOSOS_PMM_RANGES_HPP

#include <stdint.h>
#include "sosos/boot_info.hpp"

namespace sosos::memory {
inline constexpr uint64_t kPageSize = 4096U;
inline constexpr uint64_t kPhysicalLimit = 512ULL * 1024ULL * 1024ULL * 1024ULL;

struct PageRange {
    uint64_t first;
    uint64_t end;
};

constexpr uint64_t clamp_physical_end(uint64_t base, uint64_t length) noexcept {
    if (base >= kPhysicalLimit) return kPhysicalLimit;
    return length > (kPhysicalLimit - base) ? kPhysicalLimit : base + length;
}

// Only pages wholly contained in a usable firmware range may be released.
constexpr PageRange fully_covered_pages(uint64_t base, uint64_t length) noexcept {
    if (length == 0U || base >= kPhysicalLimit) return {0U, 0U};
    const uint64_t end = clamp_physical_end(base, length);
    const uint64_t first = (base / kPageSize) + ((base % kPageSize) != 0U ? 1U : 0U);
    const uint64_t last = end / kPageSize;
    return first < last ? PageRange{first, last} : PageRange{0U, 0U};
}

// Any page touched by a reserved range remains unavailable.
constexpr PageRange reserved_pages(uint64_t base, uint64_t length) noexcept {
    if (length == 0U || base >= kPhysicalLimit) return {0U, 0U};
    const uint64_t end = clamp_physical_end(base, length);
    const uint64_t first = base / kPageSize;
    const uint64_t last = (end / kPageSize) + ((end % kPageSize) != 0U ? 1U : 0U);
    return first < last ? PageRange{first, last} : PageRange{0U, 0U};
}

// Find one contiguous metadata extent inside enabled usable E820 memory.
// Reserved/disabled/unknown records override usable records. An optional
// previously allocated extent can be excluded so independent metadata arrays
// need not share one large contiguous physical run.
inline uint64_t find_usable_range(const E820Entry* entries, uint32_t count,
                                  uint64_t required_bytes, uint64_t minimum_base,
                                  uint64_t excluded_base = 0U,
                                  uint64_t excluded_length = 0U,
                                  uint64_t excluded_base2 = 0U,
                                  uint64_t excluded_length2 = 0U,
                                  uint64_t excluded_base3 = 0U,
                                  uint64_t excluded_length3 = 0U) noexcept {
    if (entries == nullptr || count == 0U || required_bytes == 0U) return 0U;
    const uint64_t excluded_end = clamp_physical_end(excluded_base, excluded_length);
    const uint64_t excluded_end2 = clamp_physical_end(excluded_base2, excluded_length2);
    const uint64_t excluded_end3 = clamp_physical_end(excluded_base3, excluded_length3);
    for (uint32_t i = 0U; i < count; ++i) {
        const E820Entry& usable = entries[i];
        if (usable.type != 1U || (usable.attributes & 1U) == 0U ||
            usable.base >= kPhysicalLimit) continue;
        uint64_t candidate = usable.base < minimum_base ? minimum_base : usable.base;
        const uint64_t remainder = candidate % kPageSize;
        if (remainder != 0U) {
            const uint64_t add = kPageSize - remainder;
            if (candidate > UINT64_MAX - add) continue;
            candidate += add;
        }
        const uint64_t usable_end = clamp_physical_end(usable.base, usable.length);
        while (candidate <= usable_end && required_bytes <= usable_end - candidate) {
            const uint64_t candidate_end = candidate + required_bytes;
            uint64_t skip_to = 0U;
            for (uint32_t j = 0U; j < count; ++j) {
                const E820Entry& reserved = entries[j];
                if (reserved.type == 1U && (reserved.attributes & 1U) != 0U)
                    continue;
                const uint64_t reserved_end = clamp_physical_end(
                    reserved.base, reserved.length);
                if (candidate < reserved_end && reserved.base < candidate_end &&
                    reserved_end > skip_to) skip_to = reserved_end;
            }
            if (excluded_length != 0U && candidate < excluded_end &&
                excluded_base < candidate_end && excluded_end > skip_to)
                skip_to = excluded_end;
            if (excluded_length2 != 0U && candidate < excluded_end2 &&
                excluded_base2 < candidate_end && excluded_end2 > skip_to)
                skip_to = excluded_end2;
            if (excluded_length3 != 0U && candidate < excluded_end3 &&
                excluded_base3 < candidate_end && excluded_end3 > skip_to)
                skip_to = excluded_end3;
            if (skip_to == 0U) return candidate;
            const uint64_t remainder_after_skip = skip_to % kPageSize;
            if (remainder_after_skip != 0U) {
                const uint64_t add = kPageSize - remainder_after_skip;
                if (skip_to > UINT64_MAX - add) break;
                skip_to += add;
            }
            candidate = skip_to;
        }
    }
    return 0U;
}

// Return the first clear page bit in [first_page, end_page), or UINT64_MAX.
inline uint64_t find_free_page(const uint8_t* used_bitmap,
                               uint64_t first_page, uint64_t end_page) noexcept {
    if (used_bitmap == nullptr || first_page >= end_page) return UINT64_MAX;
    uint64_t page = first_page;
    while (page < end_page) {
        const uint64_t byte_index = page >> 3U;
        const uint32_t first_bit = static_cast<uint32_t>(page & 7U);
        uint8_t free_bits = static_cast<uint8_t>(~used_bitmap[byte_index]);
        free_bits &= static_cast<uint8_t>(0xFFU << first_bit);
        const uint64_t byte_end = (byte_index + 1U) * 8U;
        if (byte_end > end_page && (end_page & 7U) != 0U) {
            free_bits &= static_cast<uint8_t>((1U << (end_page & 7U)) - 1U);
        }
        if (free_bits != 0U) {
            return byte_index * 8U +
                   static_cast<uint64_t>(__builtin_ctz(static_cast<unsigned int>(free_bits)));
        }
        page = byte_end;
    }
    return UINT64_MAX;
}

inline uint64_t find_free_run(const uint8_t* bitmap,uint64_t first_page,uint64_t end_page,uint64_t count,uint64_t alignment_pages) noexcept {
 if(bitmap==nullptr||count==0U||alignment_pages==0U||first_page>=end_page||count>end_page-first_page)return UINT64_MAX;
 uint64_t candidate=first_page,rem=candidate%alignment_pages;
 if(rem!=0U){const uint64_t add=alignment_pages-rem;if(add>UINT64_MAX-candidate)return UINT64_MAX;candidate+=add;}
 while(candidate<=end_page-count){
  uint64_t offset=0U;
  while(offset<count){const uint64_t page=candidate+offset;if((bitmap[page>>3U]&static_cast<uint8_t>(1U<<(page&7U)))!=0U)break;++offset;}
  if(offset==count)return candidate;
  const uint64_t next=candidate+offset+1U;if(next<candidate)return UINT64_MAX;candidate=next;
  rem=candidate%alignment_pages;if(rem!=0U){const uint64_t add=alignment_pages-rem;if(add>UINT64_MAX-candidate)return UINT64_MAX;candidate+=add;}
 }
 return UINT64_MAX;
}

// Firmware maps may contain overlapping records. Apply all usable ranges
// first, then re-reserve every disabled, reserved, or unknown range.
template <typename ReleaseRange, typename ReserveRange>
void apply_e820_policy(const E820Entry* entries, uint32_t count,
                       ReleaseRange release_range, ReserveRange reserve_range) noexcept {
    for (uint32_t i = 0; i < count; ++i) {
        const E820Entry& entry = entries[i];
        if (entry.type == 1U && (entry.attributes & 1U) != 0U) {
            release_range(entry.base, entry.length);
        }
    }
    for (uint32_t i = 0; i < count; ++i) {
        const E820Entry& entry = entries[i];
        if (entry.type != 1U || (entry.attributes & 1U) == 0U) {
            reserve_range(entry.base, entry.length);
        }
    }
}
}

#endif

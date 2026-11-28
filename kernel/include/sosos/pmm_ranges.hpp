#ifndef SOSOS_PMM_RANGES_HPP
#define SOSOS_PMM_RANGES_HPP

#include <stdint.h>

namespace sosos::memory {
inline constexpr uint64_t kPageSize = 4096U;
inline constexpr uint64_t kPhysicalLimit = 4ULL * 1024ULL * 1024ULL * 1024ULL;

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
}

#endif

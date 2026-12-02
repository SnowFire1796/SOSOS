#include "sosos/pmm_ranges.hpp"
#include <cstdlib>
#include <iostream>

using sosos::memory::PageRange;
static uint8_t high_bitmap[16U * 1024U * 1024U];

static bool equal(PageRange actual, uint64_t first, uint64_t end) {
    return actual.first == first && actual.end == end;
}

int main() {
    using namespace sosos::memory;
    if (!equal(fully_covered_pages(0x1003U, 0x5FFDU), 2U, 7U)) return 1;
    if (!equal(fully_covered_pages(0x2000U, 0x3000U), 2U, 5U)) return 2;
    if (!equal(fully_covered_pages(0x2001U, 0x0FFFU), 0U, 0U)) return 3;
    if (!equal(reserved_pages(0x1001U, 0x1000U), 1U, 3U)) return 4;
    if (!equal(reserved_pages(0x2000U, 0x1000U), 2U, 3U)) return 5;
    if (!equal(reserved_pages(kPhysicalLimit - 8U, 64U),
               (kPhysicalLimit / kPageSize) - 1U,
               kPhysicalLimit / kPageSize)) return 6;
    if (!equal(fully_covered_pages(kPhysicalLimit - 8U, 64U), 0U, 0U)) return 7;
    if (!equal(reserved_pages(kPhysicalLimit, 4096U), 0U, 0U)) return 8;
    if (!equal(fully_covered_pages(0U, 0U), 0U, 0U)) return 9;
    if (clamp_physical_end(kPhysicalLimit - 16U, UINT64_MAX) != kPhysicalLimit) return 10;
    if (clamp_physical_end(0x1000U, 0x2000U) != 0x3000U) return 11;
    constexpr uint64_t kAbove4GiB = 4ULL * 1024ULL * 1024ULL * 1024ULL;
    constexpr uint64_t kAbove64GiB = 64ULL * 1024ULL * 1024ULL * 1024ULL;
    if (!equal(fully_covered_pages(kAbove4GiB + 0x1000U, 0x3000U),
               (kAbove4GiB / kPageSize) + 1U,
               (kAbove4GiB / kPageSize) + 4U)) return 21;
    if (!equal(reserved_pages(kAbove4GiB + 0x1001U, 0x1000U),
               (kAbove4GiB / kPageSize) + 1U,
               (kAbove4GiB / kPageSize) + 3U)) return 22;
    if (clamp_physical_end(kAbove4GiB, 0x2000U) != kAbove4GiB + 0x2000U)
        return 23;
    if (!equal(fully_covered_pages(kAbove64GiB + 0x1000U, 0x3000U),
               (kAbove64GiB / kPageSize) + 1U,
               (kAbove64GiB / kPageSize) + 4U)) return 26;
    if (clamp_physical_end(kAbove64GiB, 0x2000U) != kAbove64GiB + 0x2000U)
        return 27;

    const uint8_t bitmap[] = {0xFFU, 0xFDU, 0xFEU, 0xFFU};
    if (find_free_page(bitmap, 0U, 32U) != 9U) return 12;
    if (find_free_page(bitmap, 10U, 32U) != 16U) return 13;
    if (find_free_page(bitmap, 0U, 8U) != UINT64_MAX) return 14;
    if (find_free_page(bitmap, 31U, 31U) != UINT64_MAX) return 15;
    if (find_free_page(nullptr, 0U, 8U) != UINT64_MAX) return 16;

    const uint8_t runs[] = {0x0FU,0xF0U,0xFFU,0xFFU};
    if(find_free_run(runs,0U,32U,8U,4U)!=4U)return 18;
    if(find_free_run(runs,0U,32U,10U,1U)!=UINT64_MAX)return 19;
    if(find_free_run(runs,7U,9U,3U,1U)!=UINT64_MAX)return 20;

    for (uint32_t i = 0U; i < sizeof(high_bitmap); ++i) high_bitmap[i] = 0xFFU;
    const uint64_t high_page = (kAbove64GiB / kPageSize) + 4U;
    for (uint64_t page = high_page; page < high_page + 4U; ++page)
        high_bitmap[page >> 3U] &= static_cast<uint8_t>(~(1U << (page & 7U)));
    if (find_free_page(high_bitmap, high_page, high_page + 4U) != high_page)
        return 24;
    if (find_free_run(high_bitmap, high_page, high_page + 4U, 4U, 4U) != high_page)
        return 25;

    // Reserved and disabled records must override overlapping usable records.
    const sosos::E820Entry map[] = {
        {0x1000U, 0x9000U, 1U, 1U},
        {0x4000U, 0x2000U, 2U, 1U},
        {0x2000U, 0x2000U, 1U, 0U},
        {0xA000U, 0x1000U, 99U, 1U}
    };
    bool free_pages[12] = {};
    apply_e820_policy(map, 4U,
        [&free_pages](uint64_t base, uint64_t length) noexcept {
            const PageRange range = fully_covered_pages(base, length);
            for (uint64_t page = range.first; page < range.end; ++page) free_pages[page] = true;
        },
        [&free_pages](uint64_t base, uint64_t length) noexcept {
            const PageRange range = reserved_pages(base, length);
            for (uint64_t page = range.first; page < range.end; ++page) free_pages[page] = false;
        });
    if (!free_pages[1] || free_pages[2] || free_pages[3] ||
        free_pages[4] || free_pages[5] || !free_pages[6] ||
        !free_pages[9] || free_pages[10]) return 17;

    // PMM's two metadata bitmaps may occupy separate usable extents. A
    // reserved overlap must be skipped, and the second search must not reuse
    // the first bitmap's physical range.
    constexpr uint64_t kBitmapExtent = 16ULL * 1024ULL * 1024ULL;
    const sosos::E820Entry fragmented_map[] = {
        {0x400000ULL, 24ULL * 1024ULL * 1024ULL, 1U, 1U},
        {0xC00000ULL, 4ULL * 1024ULL * 1024ULL, 2U, 1U},
        {0x2000000ULL, kBitmapExtent, 1U, 1U},
        {0x4000000ULL, kBitmapExtent, 1U, 1U}
    };
    const uint64_t first_metadata = find_usable_range(
        fragmented_map, 4U, kBitmapExtent, 0x400000ULL);
    if (first_metadata != 0x2000000ULL) return 28;
    const uint64_t second_metadata = find_usable_range(
        fragmented_map, 4U, kBitmapExtent, 0x400000ULL,
        first_metadata, kBitmapExtent);
    if (second_metadata != 0x4000000ULL) return 29;

    constexpr uint64_t kUserWindowBase = 64ULL * 1024ULL * 1024ULL * 1024ULL;
    constexpr uint64_t kStackWindowBase = 511ULL * 1024ULL * 1024ULL * 1024ULL;
    constexpr uint64_t kWindowSize = 1ULL * 1024ULL * 1024ULL * 1024ULL;
    const sosos::E820Entry virtual_window_map[] = {
        {kUserWindowBase, kWindowSize, 1U, 1U},
        {kUserWindowBase + kWindowSize + kBitmapExtent, kBitmapExtent, 1U, 1U},
        {kStackWindowBase - kBitmapExtent, kBitmapExtent, 1U, 1U},
        {kStackWindowBase, kWindowSize, 1U, 1U}
    };
    const uint64_t outside_user_window = find_usable_range(
        virtual_window_map, 4U, kBitmapExtent, kUserWindowBase,
        0U, 0U, kUserWindowBase, kWindowSize, kStackWindowBase, kWindowSize);
    if (outside_user_window != kUserWindowBase + kWindowSize + kBitmapExtent)
        return 30;
    const uint64_t outside_both_windows = find_usable_range(
        virtual_window_map, 4U, kBitmapExtent, kUserWindowBase,
        outside_user_window, kBitmapExtent,
        kUserWindowBase, kWindowSize, kStackWindowBase, kWindowSize);
    if (outside_both_windows != kStackWindowBase - kBitmapExtent)
        return 31;

    std::cout << "PASS: PMM range arithmetic, E820 overlap policy, and bitmap scan tests\n";
    return EXIT_SUCCESS;
}

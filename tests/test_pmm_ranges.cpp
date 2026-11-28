#include "sosos/pmm_ranges.hpp"
#include <cstdlib>
#include <iostream>

using sosos::memory::PageRange;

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
    std::cout << "PASS: PMM page-range alignment, clipping, and overflow tests\n";
    return EXIT_SUCCESS;
}

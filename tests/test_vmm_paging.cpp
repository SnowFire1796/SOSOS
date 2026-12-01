#include "sosos/vmm_paging.hpp"
#include "sosos/user_abi.hpp"
#include <cstdlib>
#include <iostream>

int main() {
    using namespace sosos::vmm;
    if (!valid_virtual_address(0U) ||
        !valid_virtual_address(kLowCanonicalLimit - 1U) ||
        valid_virtual_address(kLowCanonicalLimit) ||
        valid_virtual_address(0xFFFF800000000000ULL)) return 1;
    if (pml4_index(0x0000007FFFFFFFFFULL) != 0U ||
        pdpt_index(0x40000000ULL) != 1U ||
        pdpt_index(sosos::user_abi::kUserAddressMin) != 64U ||
        pd_index(0x12345000ULL) != 0x91U ||
        pt_index(0x12345ABCULL) != 0x145U) return 2;

    if (!valid_permissions(0U) ||
        !valid_permissions(kNoExecute) ||
        !valid_permissions(kWritable | kNoExecute | kUser) ||
        valid_permissions(kWritable) ||
        valid_permissions(kWritable | kNoExecute | kGlobal | (1ULL << 12U))) return 3;

    const uint64_t leaf = make_page_entry(0x12345000ULL, kWritable | kNoExecute | kUser);
    if ((leaf & kPhysicalAddressMask) != 0x12345000ULL ||
        (leaf & (kPresent | kWritable | kNoExecute | kUser)) !=
            (kPresent | kWritable | kNoExecute | kUser) ||
        make_page_entry(0x12345001ULL, kNoExecute) != 0U ||
        make_page_entry(0x12345000ULL, kWritable) != 0U) return 4;

    const uint64_t large = 0x00200000ULL | kPresent | kWritable |
                           kLargePage | kNoExecute | kAccessed | kDirty | kGlobal;
    const uint64_t split = split_large_page_entry(large, 7U);
    if ((split & kPhysicalAddressMask) != 0x00207000ULL ||
        (split & (kPresent | kWritable | kNoExecute | kAccessed | kDirty | kGlobal)) !=
            (kPresent | kWritable | kNoExecute | kAccessed | kDirty | kGlobal) ||
        (split & kPagePat) != 0U ||
        split_large_page_entry(large, 512U) != 0U ||
        split_large_page_entry(0U, 0U) != 0U) return 5;

    const uint64_t large_pat = 0x00400000ULL | kPresent | kLargePage |
                               kLargePagePat | kUser | kNoExecute;
    const uint64_t split_pat = split_large_page_entry(large_pat, 3U);
    if ((split_pat & kPhysicalAddressMask) != 0x00403000ULL ||
        (split_pat & (kPagePat | kUser | kNoExecute)) !=
            (kPagePat | kUser | kNoExecute)) return 6;

    std::cout << "PASS: VMM address, permission, leaf-entry, and large-page split tests\n";
    return EXIT_SUCCESS;
}

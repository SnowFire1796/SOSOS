#include "sosos/kernel.hpp"
namespace sosos {
bool vmm_validate_boot_mapping() noexcept {
    uint64_t cr3 = 0;
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    const auto* pml4 = reinterpret_cast<const volatile uint64_t*>(cr3 & ~0xFFFULL);
    if ((pml4[0] & 0x3U) != 0x3U) return false;
    const auto* pdpt = reinterpret_cast<const volatile uint64_t*>(pml4[0] & ~0xFFFULL);
    if ((pdpt[0] & 0x3U) != 0x3U) return false;
    const auto* pd = reinterpret_cast<const volatile uint64_t*>(pdpt[0] & ~0xFFFULL);
    for (uint64_t i = 0; i < 512U; ++i) {
        const uint64_t entry = pd[i];
        if ((entry & 0x83U) != 0x83U || (entry & 0x000FFFFFFFE00000ULL) != (i << 21U)) return false;
    }
    return true;
}
}

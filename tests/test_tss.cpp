#include "sosos/tss.hpp"
#include <cstdlib>
#include <iostream>

int main() {
    using namespace sosos;

    constexpr uint64_t base = 0xFFFF800012345678ULL;
    constexpr uint32_t limit = 0x67U;
    constexpr TssDescriptorWords descriptor = make_tss_descriptor(base, limit);
    constexpr uint64_t access = (descriptor.low >> 40U) & 0xFFULL;

    if (sizeof(Tss64) != 104U ||
        offsetof(Tss64, rsp0) != 4U ||
        offsetof(Tss64, ist1) != 36U ||
        offsetof(Tss64, iomap_base) != 102U ||
        tss_descriptor_base(descriptor) != base ||
        tss_descriptor_limit(descriptor) != limit ||
        access != 0x89ULL ||
        kUserCodeSelector != 0x2BU ||
        kUserDataSelector != 0x33U ||
        kTssSelector != 0x38U) {
        return EXIT_FAILURE;
    }

    std::cout << "PASS: x86-64 TSS layout, 64-bit descriptor encoding, and selectors\n";
    return EXIT_SUCCESS;
}

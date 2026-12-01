#include "sosos/boot_validation.hpp"
#include <cstdlib>
#include <iostream>

int main() {
    using namespace sosos;
    BootInfoV1 good{
        kBootInfoMagic, kBootInfoVersion,
        static_cast<uint32_t>(sizeof(BootInfoV1)), FirmwareType::Bios,
        0U, boot::kE820MapAddress, 2U, 0U,
        boot::kKernelLoadAddress, 0x18000U, 0U
    };
    if (!boot::valid_boot_info(&good, boot::kBootInfoAddress)) return 1;
    if (boot::valid_boot_info(nullptr, boot::kBootInfoAddress)) return 2;
    if (boot::valid_boot_info(&good, boot::kBootInfoAddress + 8U)) return 3;

    BootInfoV1 bad = good; bad.magic ^= 1U;
    if (boot::valid_boot_info(&bad, boot::kBootInfoAddress)) return 4;
    bad = good; bad.version++;
    if (boot::valid_boot_info(&bad, boot::kBootInfoAddress)) return 5;
    bad = good; bad.struct_size--;
    if (boot::valid_boot_info(&bad, boot::kBootInfoAddress)) return 6;
    bad = good; bad.firmware = FirmwareType::Uefi;
    if (boot::valid_boot_info(&bad, boot::kBootInfoAddress)) return 7;
    bad = good; bad.reserved = 1U;
    if (boot::valid_boot_info(&bad, boot::kBootInfoAddress)) return 8;
    bad = good; bad.memory_map_address++;
    if (boot::valid_boot_info(&bad, boot::kBootInfoAddress)) return 9;
    bad = good; bad.memory_map_count = 0U;
    if (boot::valid_boot_info(&bad, boot::kBootInfoAddress)) return 10;
    bad = good; bad.memory_map_count = boot::kMaxE820Entries + 1U;
    if (boot::valid_boot_info(&bad, boot::kBootInfoAddress)) return 11;
    bad = good; bad.kernel_physical_base++;
    if (boot::valid_boot_info(&bad, boot::kBootInfoAddress)) return 12;
    bad = good; bad.kernel_size = 0U;
    if (boot::valid_boot_info(&bad, boot::kBootInfoAddress)) return 13;
    bad = good; bad.kernel_size = boot::kMaxKernelMemorySize + 1U;
    if (boot::valid_boot_info(&bad, boot::kBootInfoAddress)) return 14;

    const E820Entry valid_map[] = {
        {0x100000U, 0x3F00000U, 1U, 1U},
        {0xF0000000U, 0x10000000U, 2U, 1U}
    };
    E820Entry maximum_map[boot::kMaxE820Entries]{};
    for (uint32_t i = 0U; i < boot::kMaxE820Entries; ++i)
        maximum_map[i] = {0x100000ULL + static_cast<uint64_t>(i) * 0x2000ULL,
                          0x1000U, 1U, 1U};
    good.memory_map_count = boot::kMaxE820Entries;
    if (!boot::valid_boot_info(&good, boot::kBootInfoAddress)) return 22;
    if (!boot::valid_e820_entries(maximum_map, boot::kMaxE820Entries)) return 23;
    good.memory_map_count = 2U;
    if (!boot::valid_e820_entries(valid_map, 2U)) return 15;
    if (boot::valid_e820_entries(nullptr, 2U)) return 16;
    if (boot::valid_e820_entries(valid_map, 0U)) return 17;
    if (boot::valid_e820_entries(valid_map, boot::kMaxE820Entries + 1U)) return 18;
    E820Entry invalid[] = {{0x1000U, 0U, 1U, 1U}};
    if (boot::valid_e820_entries(invalid, 1U)) return 19;
    invalid[0] = {UINT64_MAX - 3U, 8U, 1U, 1U};
    if (boot::valid_e820_entries(invalid, 1U)) return 20;
    invalid[0] = {0x1000U, 0x1000U, 0U, 1U};
    if (boot::valid_e820_entries(invalid, 1U)) return 21;

    std::cout << "PASS: BIOS BootInfo and E820 validation tests\n";
    return EXIT_SUCCESS;
}

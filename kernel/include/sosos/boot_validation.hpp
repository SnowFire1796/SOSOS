#ifndef SOSOS_BOOT_VALIDATION_HPP
#define SOSOS_BOOT_VALIDATION_HPP

#include <stdint.h>
#include "sosos/boot_info.hpp"

namespace sosos::boot {
inline constexpr uint64_t kBootInfoAddress = 0x5000U;
inline constexpr uint64_t kE820MapAddress = 0x6000U;
inline constexpr uint32_t kMaxE820Entries = 256U;
inline constexpr uint64_t kKernelLoadAddress = 0x100000U;
inline constexpr uint32_t kMaxKernelMemorySize = 512U * 1024U;

constexpr bool valid_boot_info(const BootInfoV1* info, uint64_t physical_address) noexcept {
    if (info == nullptr || physical_address != kBootInfoAddress) return false;
    if (info->magic != kBootInfoMagic || info->version != kBootInfoVersion ||
        info->struct_size != sizeof(BootInfoV1) || info->firmware != FirmwareType::Bios) return false;
    if (info->reserved != 0U || info->reserved2 != 0U || info->reserved3 != 0U) return false;
    if (info->memory_map_address != kE820MapAddress ||
        info->memory_map_count == 0U || info->memory_map_count > kMaxE820Entries) return false;
    if (info->kernel_physical_base != kKernelLoadAddress || info->kernel_size == 0U ||
        info->kernel_size > kMaxKernelMemorySize) return false;
    if (info->kernel_physical_base > UINT64_MAX - info->kernel_size) return false;
    return true;
}

inline bool valid_e820_entries(const E820Entry* entries, uint32_t count) noexcept {
    if (entries == nullptr || count == 0U || count > kMaxE820Entries) return false;
    for (uint32_t i = 0; i < count; ++i) {
        const E820Entry& entry = entries[i];
        if (entry.type == 0U || entry.length == 0U ||
            entry.length > UINT64_MAX - entry.base) return false;
    }
    return true;
}
}

#endif

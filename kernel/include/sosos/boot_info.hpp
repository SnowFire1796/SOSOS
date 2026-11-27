#ifndef SOSOS_BOOT_INFO_HPP
#define SOSOS_BOOT_INFO_HPP

#include <stdint.h>

namespace sosos {

inline constexpr uint64_t kBootInfoMagic = 0x314942534F534F53ULL; // "SOSOSBI1"
inline constexpr uint32_t kBootInfoVersion = 1;

enum class FirmwareType : uint32_t {
    Bios = 1,
    Uefi = 2,
};

// Version 1 is deliberately small. Fields are fixed-width so the firmware
// front ends and the kernel can share a stable, architecture-specific ABI.
struct BootInfoV1 {
    uint64_t magic;
    uint32_t version;
    uint32_t struct_size;
    FirmwareType firmware;
    uint32_t reserved;
};

static_assert(sizeof(BootInfoV1) == 24, "BootInfoV1 layout changed");
static_assert(alignof(BootInfoV1) == alignof(uint64_t), "unexpected alignment");

} // namespace sosos

#endif // SOSOS_BOOT_INFO_HPP

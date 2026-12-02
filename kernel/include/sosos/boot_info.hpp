#ifndef SOSOS_BOOT_INFO_HPP
#define SOSOS_BOOT_INFO_HPP
#include <stdint.h>
namespace sosos {
inline constexpr uint64_t kBootInfoMagic=0x314942534F534F53ULL;
inline constexpr uint32_t kBootInfoVersion=2U;
enum class FirmwareType:uint32_t { Bios=1,Uefi=2 };
struct BootInfoV2 {
 uint64_t magic;uint32_t version;uint32_t struct_size;FirmwareType firmware;uint32_t reserved;
 uint64_t memory_map_address;uint32_t memory_map_count;uint32_t reserved2;
 uint64_t kernel_physical_base;uint32_t kernel_size;uint32_t reserved3;
 uint64_t framebuffer_address;uint32_t framebuffer_pitch;uint32_t framebuffer_width;
 uint32_t framebuffer_height;uint16_t framebuffer_bpp;
 uint8_t red_mask_size;uint8_t red_field_position;uint8_t green_mask_size;
 uint8_t green_field_position;uint8_t blue_mask_size;uint8_t blue_field_position;
 uint32_t framebuffer_reserved;
};
using BootInfoV1=BootInfoV2;
struct E820Entry { uint64_t base;uint64_t length;uint32_t type;uint32_t attributes; };
static_assert(sizeof(BootInfoV2)==88,"BootInfoV2 layout changed");
static_assert(__builtin_offsetof(BootInfoV2,framebuffer_address)==56,"BootInfoV2 framebuffer offset changed");
static_assert(sizeof(E820Entry)==24,"E820Entry layout changed");
}
#endif

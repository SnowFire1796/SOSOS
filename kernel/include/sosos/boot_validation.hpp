#ifndef SOSOS_BOOT_VALIDATION_HPP
#define SOSOS_BOOT_VALIDATION_HPP
#include <stdint.h>
#include "sosos/boot_info.hpp"
#include "sosos/graphics_format.hpp"
namespace sosos::boot {
inline constexpr uint64_t kBootInfoAddress=0x5000U,kE820MapAddress=0x6000U,kKernelLoadAddress=0x100000U;
inline constexpr uint32_t kMaxE820Entries=256U,kMaxKernelMemorySize=512U*1024U;
constexpr bool valid_boot_info(const BootInfoV1* i,uint64_t address) noexcept {
 if(i==nullptr||address!=kBootInfoAddress||i->magic!=kBootInfoMagic||
    i->version!=kBootInfoVersion||i->struct_size!=sizeof(BootInfoV1)||
    i->firmware!=FirmwareType::Bios)return false;
 if(i->reserved!=0U||i->reserved2!=0U||i->reserved3!=0U||i->framebuffer_reserved!=0U)return false;
 if(i->memory_map_address!=kE820MapAddress||i->memory_map_count==0U||
    i->memory_map_count>kMaxE820Entries)return false;
 if(i->kernel_physical_base!=kKernelLoadAddress||i->kernel_size==0U||
    i->kernel_size>kMaxKernelMemorySize||i->kernel_physical_base>UINT64_MAX-i->kernel_size)return false;
 const graphics::FramebufferInfo fb{i->framebuffer_address,i->framebuffer_pitch,
  i->framebuffer_width,i->framebuffer_height,i->framebuffer_bpp,i->red_mask_size,
  i->red_field_position,i->green_mask_size,i->green_field_position,
  i->blue_mask_size,i->blue_field_position};
 return graphics::valid_framebuffer(fb);
}
inline bool valid_e820_entries(const E820Entry* entries,uint32_t count) noexcept {
 if(entries==nullptr||count==0U||count>kMaxE820Entries)return false;
 for(uint32_t n=0U;n<count;++n){const E820Entry& e=entries[n];
  if(e.type==0U||e.length==0U||e.length>UINT64_MAX-e.base)return false;}
 return true;
}
}
#endif

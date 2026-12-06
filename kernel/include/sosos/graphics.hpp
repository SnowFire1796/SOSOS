#ifndef SOSOS_GRAPHICS_HPP
#define SOSOS_GRAPHICS_HPP
#include "sosos/boot_info.hpp"
namespace sosos::graphics {
bool initialize(const BootInfoV1& boot_info) noexcept;
bool available() noexcept;
void draw_core_desktop() noexcept;
uint32_t width() noexcept;
uint32_t height() noexcept;
bool present_span(uint32_t y,uint32_t x,const uint32_t* argb,uint32_t count) noexcept;
bool present_row(uint32_t y,const uint32_t* argb,uint32_t count) noexcept;
}
#endif

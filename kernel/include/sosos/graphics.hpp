#ifndef SOSOS_GRAPHICS_HPP
#define SOSOS_GRAPHICS_HPP
#include "sosos/boot_info.hpp"
namespace sosos::graphics {
bool initialize(const BootInfoV1& boot_info) noexcept;
bool available() noexcept;
void draw_core_desktop() noexcept;
}
#endif

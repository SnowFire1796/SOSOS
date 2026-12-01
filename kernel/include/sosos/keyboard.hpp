#ifndef SOSOS_KEYBOARD_HPP
#define SOSOS_KEYBOARD_HPP
#include <stdint.h>
namespace sosos {
bool keyboard_init() noexcept;
void keyboard_interrupt() noexcept;
uint32_t keyboard_read_scancodes(uint8_t* output,uint32_t capacity) noexcept;
uint64_t keyboard_dropped_scancodes() noexcept;
}
#endif

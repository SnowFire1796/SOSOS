#ifndef SOSOS_USB_UHCI_HPP
#define SOSOS_USB_UHCI_HPP
#include <stdint.h>
namespace sosos {
struct UsbMouseReport { uint8_t buttons;int8_t delta_x;int8_t delta_y; };
bool usb_uhci_init() noexcept;
uint32_t usb_keyboard_read_scancodes(uint8_t* output,uint32_t capacity) noexcept;
bool usb_mouse_read_report(UsbMouseReport* output) noexcept;
bool usb_uhci_keyboard_present() noexcept;
bool usb_uhci_mouse_present() noexcept;
}
#endif

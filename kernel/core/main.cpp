#include "sosos/boot_info.hpp"

namespace {

inline void out8(uint16_t port, uint8_t value) noexcept {
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

inline uint8_t in8(uint16_t port) noexcept {
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

void serial_initialize() noexcept {
    constexpr uint16_t kCom1 = 0x3F8;
    out8(kCom1 + 1, 0x00); // Disable UART interrupts.
    out8(kCom1 + 3, 0x80); // Enable divisor latch.
    out8(kCom1 + 0, 0x03); // 38400 baud divisor, low byte.
    out8(kCom1 + 1, 0x00); // Divisor, high byte.
    out8(kCom1 + 3, 0x03); // 8 data bits, no parity, one stop bit.
    out8(kCom1 + 2, 0xC7); // Enable and clear FIFO.
    out8(kCom1 + 4, 0x0B); // IRQs enabled, RTS/DSR set.
}

void serial_write_char(char value) noexcept {
    constexpr uint16_t kLineStatus = 0x3FD;
    constexpr uint16_t kData = 0x3F8;
    for (uint32_t spin = 0; spin < 100000U; ++spin) {
        if ((in8(kLineStatus) & 0x20U) != 0U) {
            out8(kData, static_cast<uint8_t>(value));
            return;
        }
    }
}

void serial_write(const char* text) noexcept {
    while (*text != '\0') {
        if (*text == '\n') {
            serial_write_char('\r');
        }
        serial_write_char(*text++);
    }
}

[[noreturn]] void halt_forever() noexcept {
    for (;;) {
        __asm__ volatile("cli; hlt" : : : "memory");
    }
}

} // namespace

extern "C" [[noreturn]] void kernel_main(const sosos::BootInfoV1* boot_info) noexcept {
    serial_initialize();
    serial_write("SOSOS: x86_64 kernel entry reached\n");

    if (boot_info == nullptr) {
        serial_write("SOSOS: ERROR: missing boot information\n");
        halt_forever();
    }

    if (boot_info->magic != sosos::kBootInfoMagic ||
        boot_info->version != sosos::kBootInfoVersion ||
        boot_info->struct_size < sizeof(sosos::BootInfoV1) ||
        boot_info->reserved != 0U) {
        serial_write("SOSOS: ERROR: invalid boot information header\n");
        halt_forever();
    }

    if (boot_info->firmware == sosos::FirmwareType::Bios) {
        serial_write("SOSOS: firmware path: BIOS\n");
    } else if (boot_info->firmware == sosos::FirmwareType::Uefi) {
        serial_write("SOSOS: firmware path: UEFI\n");
    } else {
        serial_write("SOSOS: ERROR: unsupported firmware identifier\n");
        halt_forever();
    }

    serial_write("SOSOS: boot handoff header accepted\n");
    halt_forever();
}

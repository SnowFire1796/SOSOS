#include "sosos/kernel.hpp"
#include "sosos/tss.hpp"

namespace sosos {
namespace {
struct __attribute__((packed)) IdtEntry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t attributes;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
};
struct __attribute__((packed)) Idtr {
    uint16_t limit;
    uint64_t base;
};
alignas(16) IdtEntry idt[256];

void set_gate(uint8_t vector, void (*handler)(), uint8_t ist_index = 0U) noexcept {
    const uint64_t address = reinterpret_cast<uint64_t>(handler);
    idt[vector] = {static_cast<uint16_t>(address), kKernelCodeSelector,
                   static_cast<uint8_t>(ist_index & 0x7U), 0x8E,
                   static_cast<uint16_t>(address >> 16U),
                   static_cast<uint32_t>(address >> 32U), 0};
}
inline void out8(uint16_t port, uint8_t value) noexcept {
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}
}

void idt_init() noexcept {
    for (uint16_t i = 0; i < 256U; ++i) {
        set_gate(static_cast<uint8_t>(i), isr_default);
    }
    for (uint8_t i = 0; i < 32U; ++i) {
        set_gate(i, isr_exception_table[i]);
    }
    set_gate(8U, isr_exception_table[8], 1U);
    set_gate(2U, isr_exception_table[2], 2U);
    set_gate(18U, isr_exception_table[18], 3U);
    set_gate(32U, isr_timer);

    const Idtr idtr{static_cast<uint16_t>(sizeof(idt) - 1U),
                    reinterpret_cast<uint64_t>(idt)};
    __asm__ volatile("lidt %0" : : "m"(idtr));

    out8(0x20, 0x11);
    out8(0xA0, 0x11);
    out8(0x21, 0x20);
    out8(0xA1, 0x28);
    out8(0x21, 0x04);
    out8(0xA1, 0x02);
    out8(0x21, 0x01);
    out8(0xA1, 0x01);
    out8(0x21, 0xFE);
    out8(0xA1, 0xFF);
}

bool idt_self_test() noexcept {
    return idt[8].selector == kKernelCodeSelector && idt[8].ist == 1U &&
           idt[2].selector == kKernelCodeSelector && idt[2].ist == 2U &&
           idt[18].selector == kKernelCodeSelector && idt[18].ist == 3U &&
           idt[32].selector == kKernelCodeSelector && idt[32].ist == 0U &&
           idt[8].attributes == 0x8EU && idt[2].attributes == 0x8EU &&
           idt[18].attributes == 0x8EU && idt[32].attributes == 0x8EU;
}
}

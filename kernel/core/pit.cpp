#include "sosos/kernel.hpp"
#include "sosos/ipc.hpp"
namespace sosos {
namespace { uint64_t ticks = 0; inline void out8(uint16_t p, uint8_t v) noexcept { __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(p)); } }
void pit_init(uint32_t hz) noexcept {
    if (hz == 0U || hz > 1193182U) hz = 100U;
    const uint32_t divisor = 1193182U / hz;
    out8(0x43, 0x36); out8(0x40, static_cast<uint8_t>(divisor & 0xFFU)); out8(0x40, static_cast<uint8_t>((divisor >> 8U) & 0xFFU));
    __asm__ volatile("sti" : : : "memory");
}
uint64_t timer_ticks() noexcept { return __atomic_load_n(&ticks, __ATOMIC_RELAXED); }
void scheduler_tick() noexcept { __atomic_add_fetch(&ticks, 1ULL, __ATOMIC_RELAXED); ipc::tick(); }
}

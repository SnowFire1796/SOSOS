#ifndef SOSOS_KERNEL_HPP
#define SOSOS_KERNEL_HPP
#include <stdint.h>
#include "sosos/boot_info.hpp"
namespace sosos {
void serial_init() noexcept;
void serial_write(const char* text) noexcept;
void serial_write_hex(uint64_t value) noexcept;
void pmm_init(const BootInfoV1& info) noexcept;
uint64_t pmm_alloc_page() noexcept;
uint64_t pmm_alloc_page_below(uint64_t physical_limit) noexcept;
bool pmm_free_page(uint64_t address) noexcept;
uint64_t pmm_free_pages() noexcept;
bool vmm_validate_boot_mapping() noexcept;
bool scheduler_self_test() noexcept;
void idt_init() noexcept;
void pit_init(uint32_t frequency_hz) noexcept;
uint64_t timer_ticks() noexcept;
void scheduler_init() noexcept;
void scheduler_start() noexcept;
void scheduler_yield() noexcept;
void scheduler_tick() noexcept;
}
extern "C" void context_switch(uint64_t** old_stack, uint64_t* new_stack) noexcept;
extern "C" void interrupt_dispatch(uint64_t vector) noexcept;
extern "C" void isr_default() noexcept;
extern "C" void isr_timer() noexcept;
extern "C" [[noreturn]] void exception_dispatch(uint64_t vector) noexcept;
extern "C" void (*isr_exception_table[32])() noexcept;
#endif

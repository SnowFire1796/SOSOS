#ifndef SOSOS_KERNEL_HPP
#define SOSOS_KERNEL_HPP
#include <stdint.h>
#include "sosos/boot_info.hpp"
#include "sosos/interrupt_frame.hpp"
#include "sosos/tss.hpp"
#include "sosos/keyboard.hpp"
namespace sosos {
enum class ThreadState : uint8_t {
    Free,
    Ready,
    Running,
    Suspended,
    Blocked,
    Terminated
};
using ThreadEntry = void (*)() noexcept;
using ThreadContextEntry = void (*)(uint64_t) noexcept;
void serial_init() noexcept;
void serial_write(const char* text) noexcept;
uint32_t serial_read(char* output,uint32_t capacity) noexcept;
void serial_write_hex(uint64_t value) noexcept;
void pmm_init(const BootInfoV1& info) noexcept;
uint64_t pmm_alloc_page() noexcept;
uint64_t pmm_alloc_page_below(uint64_t physical_limit) noexcept;
uint64_t pmm_alloc_contiguous_pages(uint64_t count,uint64_t alignment_pages,uint64_t physical_limit) noexcept;
bool pmm_free_contiguous_pages(uint64_t base,uint64_t count) noexcept;
bool pmm_free_page(uint64_t address) noexcept;
bool pmm_page_is_allocated(uint64_t address) noexcept;
uint64_t pmm_free_pages() noexcept;
void* pmm_heap_allocate(uint64_t bytes) noexcept;
bool pmm_heap_release(void* pointer) noexcept;
bool pmm_buddy_ready() noexcept;
bool vmm_validate_boot_mapping() noexcept;
bool vmm_init() noexcept;
bool vmm_map_page(uint64_t virtual_address, uint64_t physical_address,
                  uint64_t permissions) noexcept;
bool vmm_unmap_page(uint64_t virtual_address,
                    uint64_t* physical_address = nullptr) noexcept;
bool vmm_protect_page(uint64_t virtual_address, uint64_t permissions) noexcept;
bool vmm_translate_page(uint64_t virtual_address, uint64_t* physical_address,
                        uint64_t* permissions = nullptr) noexcept;
bool vmm_self_test() noexcept;
bool vmm_handle_page_fault(uint64_t fault_address, uint64_t error_code,
                           uint64_t* saved_instruction_pointer) noexcept;
bool scheduler_self_test() noexcept;
bool scheduler_init() noexcept;
bool scheduler_stack_self_test() noexcept;
bool scheduler_thread_lifecycle_self_test() noexcept;
uint64_t thread_create(ThreadEntry entry) noexcept;
uint64_t thread_create_context(ThreadContextEntry entry, uint64_t context) noexcept;
bool thread_wake(uint64_t handle) noexcept;
InterruptFrame* scheduler_block_current(InterruptFrame* frame) noexcept;
InterruptFrame* scheduler_yield_current(InterruptFrame* frame) noexcept;
bool scheduler_bind_current_process(uint64_t process_handle) noexcept;
bool scheduler_set_current_user_rsp0(uint64_t stack_pointer) noexcept;
bool thread_terminate(uint64_t handle) noexcept;
bool thread_suspend(uint64_t handle) noexcept;
bool thread_resume(uint64_t handle) noexcept;
bool thread_query(uint64_t handle, ThreadState* state) noexcept;
uint64_t tss_rsp0() noexcept;
bool vmm_probe_unmapped_write(uint64_t address) noexcept;
bool tss_init() noexcept;
bool tss_self_test() noexcept;
bool tss_set_rsp0(uint64_t stack_pointer) noexcept;
void idt_init() noexcept;
bool idt_self_test() noexcept;
void pit_init(uint32_t frequency_hz) noexcept;
uint64_t timer_ticks() noexcept;
void scheduler_start() noexcept;
uint64_t scheduler_context_switch_count() noexcept;
InterruptFrame* scheduler_timer_interrupt(InterruptFrame* frame) noexcept;
void scheduler_tick() noexcept;
}
extern "C" sosos::InterruptFrame* interrupt_dispatch(sosos::InterruptFrame* frame, uint64_t vector) noexcept;
extern "C" void isr_default() noexcept;
extern "C" void isr_timer() noexcept;
extern "C" void isr_keyboard() noexcept;
extern "C" void isr_syscall() noexcept;
extern "C" void exception_dispatch(uint64_t vector, uint64_t error_code,
                                  uint64_t* saved_instruction_pointer) noexcept;
extern "C" void (*isr_exception_table[32])() noexcept;
#endif

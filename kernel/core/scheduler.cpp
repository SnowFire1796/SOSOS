#include "sosos/kernel.hpp"
#include "sosos/kernel_stack.hpp"
#include "sosos/thread_handle.hpp"
#include "sosos/vmm_paging.hpp"

namespace sosos {
namespace {
constexpr uint32_t kThreadCapacity = kKernelStackSlotCount;
constexpr uint32_t kBootstrapIndex = kThreadCapacity;
constexpr uint64_t kTaskQuantumTicks = 3U;
constexpr uint64_t kDirectMapLimit = 0x40000000ULL;

using TaskEntry = void (*)() noexcept;

struct Task {
    InterruptFrame* volatile saved_frame;
    uint64_t stack_top;
    uint64_t physical_pages[kKernelStackUsablePages];
    uint32_t mapped_pages;
    volatile ThreadState state;
    uint32_t generation;
    TaskEntry entry;
};

Task tasks[kThreadCapacity + 1U];
volatile uint32_t current_index = kBootstrapIndex;
volatile bool scheduler_active = false;
uint32_t next_slot_hint = 0U;
uint64_t task_a_runs = 0U;
uint64_t task_b_runs = 0U;
uint64_t lifecycle_probe_runs = 0U;
uint64_t context_switches = 0U;
uint64_t lifecycle_probe_handle = 0U;

extern "C" uint8_t boot_stack_top[];

uint64_t bootstrap_stack_top() noexcept {
    return reinterpret_cast<uint64_t>(boot_stack_top);
}

bool interrupts_disable() noexcept {
    uint64_t flags;
    __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags) : : "memory");
    return (flags & (1ULL << 9U)) != 0U;
}

void interrupts_restore(bool enabled) noexcept {
    if (enabled) __asm__ volatile("sti" : : : "memory");
}

bool all_test_tasks_done() noexcept {
    return tasks[0].state == ThreadState::Free &&
           tasks[1].state == ThreadState::Free;
}

bool has_live_threads() noexcept {
    for (uint32_t slot = 0U; slot < kThreadCapacity; ++slot) {
        const ThreadState state = tasks[slot].state;
        if (state == ThreadState::Ready || state == ThreadState::Running ||
            state == ThreadState::Suspended) {
            return true;
        }
    }
    return false;
}

void release_task_stack(Task& task, uint32_t slot) noexcept {
    for (uint32_t page = 0U; page < task.mapped_pages; ++page) {
        uint64_t frame = 0U;
        if (vmm_unmap_page(kernel_stack_usable_page(slot, page), &frame) &&
            frame == task.physical_pages[page]) {
            (void)pmm_free_page(frame);
        }
        task.physical_pages[page] = 0U;
    }
    task.mapped_pages = 0U;
    task.stack_top = 0U;
}

bool allocate_task_stack(Task& task, uint32_t slot) noexcept {
    if (slot >= kThreadCapacity || kernel_stack_region_base(slot) == 0U) {
        return false;
    }
    task.mapped_pages = 0U;
    task.stack_top = kernel_stack_top(slot);
    for (uint32_t page = 0U; page < kKernelStackUsablePages; ++page) {
        const uint64_t physical = pmm_alloc_page_below(kDirectMapLimit);
        if (physical == 0U) {
            release_task_stack(task, slot);
            return false;
        }
        auto* memory = reinterpret_cast<uint64_t*>(physical);
        for (uint32_t word = 0U; word < 512U; ++word) {
            memory[word] = 0U;
        }
        if (!vmm_map_page(kernel_stack_usable_page(slot, page), physical,
                          vmm::kWritable | vmm::kNoExecute)) {
            (void)pmm_free_page(physical);
            release_task_stack(task, slot);
            return false;
        }
        task.physical_pages[page] = physical;
        ++task.mapped_pages;
    }
    return true;
}

void reap_terminated_threads(uint32_t running_slot) noexcept {
    const bool were_enabled = interrupts_disable();
    for (uint32_t slot = 0U; slot < kThreadCapacity; ++slot) {
        Task& task = tasks[slot];
        if (slot == running_slot || task.state != ThreadState::Terminated) {
            continue;
        }
        release_task_stack(task, slot);
        task.saved_frame = nullptr;
        task.entry = nullptr;
        task.state = ThreadState::Free;
        ++task.generation;
        if (task.generation == 0U) {
            task.generation = 1U;
        }
    }
    interrupts_restore(were_enabled);
}

bool valid_thread(uint64_t handle, uint32_t* slot_out) noexcept {
    uint32_t slot = 0U;
    uint32_t generation = 0U;
    if (!decode_thread_handle(handle, kThreadCapacity, &slot, &generation)) {
        return false;
    }
    const Task& task = tasks[slot];
    if (task.state == ThreadState::Free || task.generation != generation) {
        return false;
    }
    if (slot_out != nullptr) {
        *slot_out = slot;
    }
    return true;
}

[[noreturn]] void task_trampoline() noexcept;

void prepare_task(Task& task, TaskEntry entry) noexcept {
    uintptr_t stack_pointer = static_cast<uintptr_t>(task.stack_top);
    stack_pointer &= ~static_cast<uintptr_t>(0xFU);
    stack_pointer -= 8U;
    auto* frame = reinterpret_cast<InterruptFrame*>(
        stack_pointer - sizeof(InterruptFrame));
    *frame = InterruptFrame{};
    frame->vector = 32U;
    frame->rip = reinterpret_cast<uint64_t>(&task_trampoline);
    frame->cs = kKernelCodeSelector;
    frame->rflags = 0x202U;
    frame->rsp = static_cast<uint64_t>(stack_pointer);
    frame->ss = kKernelDataSelector;
    task.saved_frame = frame;
    task.state = ThreadState::Ready;
    task.entry = entry;
}

uint32_t choose_next_thread(uint32_t previous) noexcept {
    const uint32_t start = previous == kBootstrapIndex
        ? 0U : (previous + 1U) % kThreadCapacity;
    for (uint32_t offset = 0U; offset < kThreadCapacity; ++offset) {
        const uint32_t slot = (start + offset) % kThreadCapacity;
        if (tasks[slot].state == ThreadState::Ready) {
            return slot;
        }
    }
    if (tasks[kBootstrapIndex].state == ThreadState::Ready ||
        tasks[kBootstrapIndex].state == ThreadState::Running) {
        return kBootstrapIndex;
    }
    if (previous < kThreadCapacity &&
        tasks[previous].state == ThreadState::Ready) {
        return previous;
    }
    return kBootstrapIndex;
}

uint64_t stack_top_for(uint32_t index) noexcept {
    return index == kBootstrapIndex ? bootstrap_stack_top()
                                    : tasks[index].stack_top;
}

[[noreturn]] void task_exit() noexcept {
    const uint32_t index = current_index;
    if (index < kThreadCapacity) {
        tasks[index].state = ThreadState::Terminated;
    }
    for (;;) {
        __asm__ volatile("sti; hlt" : : : "memory");
    }
}

void task_a() noexcept {
    const uint64_t deadline = timer_ticks() + kTaskQuantumTicks;
    while (timer_ticks() < deadline) {
        __atomic_add_fetch(&task_a_runs, 1ULL, __ATOMIC_RELAXED);
    }
}

void task_b() noexcept {
    const uint64_t deadline = timer_ticks() + kTaskQuantumTicks;
    while (timer_ticks() < deadline) {
        __atomic_add_fetch(&task_b_runs, 1ULL, __ATOMIC_RELAXED);
    }
}

void lifecycle_probe() noexcept {
    __atomic_add_fetch(&lifecycle_probe_runs, 1ULL, __ATOMIC_RELAXED);
}

[[noreturn]] void task_trampoline() noexcept {
    const uint32_t index = current_index;
    if (index >= kThreadCapacity) {
        for (;;) {
            __asm__ volatile("cli; hlt" : : : "memory");
        }
    }
    const TaskEntry entry = tasks[index].entry;
    if (entry != nullptr) {
        entry();
    }
    task_exit();
}
}

uint64_t thread_create(TaskEntry entry) noexcept {
    if (entry == nullptr) {
        return 0U;
    }
    const bool were_enabled = interrupts_disable();
    uint32_t selected = kThreadCapacity;
    for (uint32_t offset = 0U; offset < kThreadCapacity; ++offset) {
        const uint32_t slot = (next_slot_hint + offset) % kThreadCapacity;
        if (tasks[slot].state == ThreadState::Free) {
            selected = slot;
            break;
        }
    }
    if (selected == kThreadCapacity) {
        interrupts_restore(were_enabled);
        return 0U;
    }

    Task& task = tasks[selected];
    if (task.generation == 0U) {
        task.generation = 1U;
    }
    if (!allocate_task_stack(task, selected)) {
        task.state = ThreadState::Free;
        interrupts_restore(were_enabled);
        return 0U;
    }
    prepare_task(task, entry);
    next_slot_hint = (selected + 1U) % kThreadCapacity;
    const uint64_t handle = make_thread_handle(selected, task.generation);
    interrupts_restore(were_enabled);
    return handle;
}

bool thread_terminate(uint64_t handle) noexcept {
    const bool were_enabled = interrupts_disable();
    uint32_t slot = 0U;
    const bool valid = valid_thread(handle, &slot);
    if (valid && tasks[slot].state != ThreadState::Terminated) {
        tasks[slot].state = ThreadState::Terminated;
    }
    interrupts_restore(were_enabled);
    return valid;
}

bool thread_suspend(uint64_t handle) noexcept {
    const bool were_enabled = interrupts_disable();
    uint32_t slot = 0U;
    const bool valid = valid_thread(handle, &slot);
    if (valid && (tasks[slot].state == ThreadState::Ready ||
                  tasks[slot].state == ThreadState::Running)) {
        tasks[slot].state = ThreadState::Suspended;
    } else {
        interrupts_restore(were_enabled);
        return false;
    }
    interrupts_restore(were_enabled);
    return true;
}

bool thread_resume(uint64_t handle) noexcept {
    const bool were_enabled = interrupts_disable();
    uint32_t slot = 0U;
    const bool valid = valid_thread(handle, &slot);
    if (valid && tasks[slot].state == ThreadState::Suspended) {
        tasks[slot].state = ThreadState::Ready;
    } else {
        interrupts_restore(were_enabled);
        return false;
    }
    interrupts_restore(were_enabled);
    return true;
}

bool thread_query(uint64_t handle, ThreadState* state) noexcept {
    if (state == nullptr) {
        return false;
    }
    const bool were_enabled = interrupts_disable();
    uint32_t slot = 0U;
    const bool valid = valid_thread(handle, &slot);
    if (valid) {
        *state = tasks[slot].state;
    }
    interrupts_restore(were_enabled);
    return valid;
}

bool scheduler_init() noexcept {
    const bool were_enabled = interrupts_disable();
    if (scheduler_active || current_index != kBootstrapIndex) {
        interrupts_restore(were_enabled);
        return false;
    }
    for (uint32_t slot = 0U; slot < kThreadCapacity; ++slot) {
        if (tasks[slot].state != ThreadState::Free ||
            tasks[slot].mapped_pages != 0U) {
            interrupts_restore(were_enabled);
            return false;
        }
        tasks[slot].saved_frame = nullptr;
        tasks[slot].stack_top = 0U;
        tasks[slot].entry = nullptr;
        if (tasks[slot].generation == 0U) {
            tasks[slot].generation = 1U;
        }
    }
    tasks[kBootstrapIndex].saved_frame = nullptr;
    tasks[kBootstrapIndex].stack_top = bootstrap_stack_top();
    tasks[kBootstrapIndex].mapped_pages = 0U;
    tasks[kBootstrapIndex].state = ThreadState::Ready;
    tasks[kBootstrapIndex].entry = nullptr;
    current_index = kBootstrapIndex;
    scheduler_active = false;
    next_slot_hint = 0U;
    lifecycle_probe_handle = 0U;
    __atomic_store_n(&task_a_runs, 0ULL, __ATOMIC_RELAXED);
    __atomic_store_n(&task_b_runs, 0ULL, __ATOMIC_RELAXED);
    __atomic_store_n(&lifecycle_probe_runs, 0ULL, __ATOMIC_RELAXED);
    __atomic_store_n(&context_switches, 0ULL, __ATOMIC_RELAXED);

    const uint64_t first = thread_create(task_a);
    const uint64_t second = first == 0U ? 0U : thread_create(task_b);
    const bool ready = first != 0U && second != 0U &&
                       tss_set_rsp0(bootstrap_stack_top());
    if (!ready) {
        for (uint32_t slot = 0U; slot < kThreadCapacity; ++slot) {
            if (tasks[slot].state != ThreadState::Free) {
                tasks[slot].state = ThreadState::Terminated;
            }
        }
        reap_terminated_threads(kBootstrapIndex);
    }
    interrupts_restore(were_enabled);
    return ready;
}

bool scheduler_stack_self_test() noexcept {
    if (tss_rsp0() != bootstrap_stack_top()) {
        return false;
    }
    for (uint32_t slot = 0U; slot < 2U; ++slot) {
        Task& task = tasks[slot];
        uint64_t guard_physical = 0U;
        if (task.mapped_pages != kKernelStackUsablePages ||
            task.stack_top != kernel_stack_top(slot) ||
            vmm_translate_page(kernel_stack_guard_low(slot), &guard_physical) ||
            vmm_translate_page(kernel_stack_guard_high(slot), &guard_physical)) {
            return false;
        }
        for (uint32_t page = 0U; page < kKernelStackUsablePages; ++page) {
            uint64_t physical = 0U;
            uint64_t permissions = 0U;
            if (!vmm_translate_page(kernel_stack_usable_page(slot, page),
                                    &physical, &permissions) ||
                physical != task.physical_pages[page] ||
                (permissions & (vmm::kWritable | vmm::kNoExecute | vmm::kUser)) !=
                    (vmm::kWritable | vmm::kNoExecute)) {
                return false;
            }
        }
        if (!vmm_probe_unmapped_write(kernel_stack_guard_low(slot)) ||
            !vmm_probe_unmapped_write(kernel_stack_guard_high(slot))) {
            return false;
        }
        if (!tss_set_rsp0(task.stack_top) || tss_rsp0() != task.stack_top ||
            tss_set_rsp0(task.stack_top + 1U) ||
            tss_set_rsp0(0x0000800000000000ULL) ||
            tss_rsp0() != task.stack_top) {
            return false;
        }
    }
    return tss_set_rsp0(bootstrap_stack_top()) &&
           tss_rsp0() == bootstrap_stack_top();
}

bool scheduler_thread_lifecycle_self_test() noexcept {
    const uint64_t handle = thread_create(lifecycle_probe);
    if (handle == 0U) {
        return false;
    }
    lifecycle_probe_handle = handle;
    ThreadState state = ThreadState::Free;
    if (!thread_query(handle, &state) || state != ThreadState::Ready ||
        !thread_suspend(handle) ||
        !thread_query(handle, &state) || state != ThreadState::Suspended ||
        !thread_resume(handle) ||
        !thread_query(handle, &state) || state != ThreadState::Ready ||
        !thread_terminate(handle) ||
        !thread_query(handle, &state) || state != ThreadState::Terminated ||
        thread_resume(handle) || thread_suspend(handle)) {
        return false;
    }
    return true;
}

void scheduler_start() noexcept {
    tasks[kBootstrapIndex].state = ThreadState::Running;
    current_index = kBootstrapIndex;
    if (!tss_set_rsp0(bootstrap_stack_top())) {
        return;
    }
    scheduler_active = true;
    while (has_live_threads()) {
        __asm__ volatile("sti; hlt" : : : "memory");
        reap_terminated_threads(kBootstrapIndex);
    }
    const bool were_enabled = interrupts_disable();
    scheduler_active = false;
    tasks[kBootstrapIndex].state = ThreadState::Running;
    interrupts_restore(were_enabled);
}

InterruptFrame* scheduler_timer_interrupt(InterruptFrame* frame) noexcept {
    scheduler_tick();
    if (!scheduler_active || frame == nullptr) {
        return frame;
    }
    const uint32_t previous = current_index;
    if (previous > kBootstrapIndex) {
        return frame;
    }
    reap_terminated_threads(previous);
    Task& outgoing = tasks[previous];
    if (outgoing.state == ThreadState::Running) {
        outgoing.saved_frame = frame;
        outgoing.state = ThreadState::Ready;
    } else if (previous < kThreadCapacity &&
               outgoing.state == ThreadState::Suspended) {
        outgoing.saved_frame = frame;
    }

    const uint32_t next = choose_next_thread(previous);
    if (next > kBootstrapIndex) {
        if (outgoing.state == ThreadState::Ready) {
            outgoing.state = ThreadState::Running;
        }
        return frame;
    }
    Task& incoming = tasks[next];
    if (incoming.saved_frame == nullptr) {
        if (outgoing.state == ThreadState::Ready) {
            outgoing.state = ThreadState::Running;
        }
        return frame;
    }
    if (next != previous && !tss_set_rsp0(stack_top_for(next))) {
        if (outgoing.state == ThreadState::Ready) {
            outgoing.state = ThreadState::Running;
        }
        return frame;
    }
    incoming.state = ThreadState::Running;
    current_index = next;
    if (next != previous) {
        __atomic_add_fetch(&context_switches, 1ULL, __ATOMIC_RELAXED);
    }
    return incoming.saved_frame;
}

bool scheduler_self_test() noexcept {
    ThreadState state = ThreadState::Free;
    const bool probe_reaped = lifecycle_probe_handle != 0U &&
        !thread_query(lifecycle_probe_handle, &state);
    return all_test_tasks_done() && probe_reaped &&
           __atomic_load_n(&task_a_runs, __ATOMIC_RELAXED) > 0U &&
           __atomic_load_n(&task_b_runs, __ATOMIC_RELAXED) > 0U &&
           __atomic_load_n(&lifecycle_probe_runs, __ATOMIC_RELAXED) == 0U &&
           __atomic_load_n(&context_switches, __ATOMIC_RELAXED) >= 4U;
}
}

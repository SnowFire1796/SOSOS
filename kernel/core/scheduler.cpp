#include "sosos/kernel.hpp"
#include "sosos/process.hpp"
#include "sosos/kernel_stack.hpp"
#include "sosos/thread_handle.hpp"
#include "sosos/vmm_paging.hpp"

namespace sosos {
namespace {
struct InterruptGuard {
    bool restore;
    InterruptGuard() noexcept {
        uint64_t flags;
        __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags) : : "memory");
        restore = (flags & (1ULL << 9U)) != 0U;
    }
    ~InterruptGuard() noexcept {
        if (restore) __asm__ volatile("sti" : : : "memory");
    }
};
constexpr uint32_t kInitialThreadCapacity = 16U;
constexpr uint32_t kBootstrapIndex = kKernelStackSlotCount;
constexpr uint64_t kTaskQuantumTicks = 3U;
constexpr uint64_t kDirectMapLimit = 512ULL * 1024ULL * 1024ULL * 1024ULL;

using TaskEntry = void (*)() noexcept;

struct Task {
    InterruptFrame* volatile saved_frame;
    uint64_t stack_top;
    uint64_t physical_pages[kKernelStackUsablePages];
    uint32_t mapped_pages;
    volatile ThreadState state;
    ThreadState suspended_from;
    uint32_t generation;
    TaskEntry entry;
    ThreadContextEntry context_entry;
    uint64_t context;
    ProcessHandle process_handle;
    uint64_t user_rsp0;
};

Task* tasks = nullptr;
uint32_t task_capacity = 0U;
Task bootstrap_task{};
volatile uint32_t current_index = kBootstrapIndex;
volatile bool scheduler_active = false;
uint32_t next_slot_hint = 0U;
uint64_t task_a_runs = 0U;
uint64_t task_b_runs = 0U;
uint64_t lifecycle_probe_runs = 0U;
uint64_t scheduler_growth_runs = 0U;
uint64_t context_switches = 0U;
uint64_t lifecycle_probe_handle = 0U;

bool ensure_task_capacity(uint32_t required) noexcept {
    if (required <= task_capacity) return true;
    if (required > kKernelStackSlotCount) return false;
    uint32_t next_capacity = task_capacity == 0U ? kInitialThreadCapacity : task_capacity;
    while (next_capacity < required) {
        if (next_capacity > kKernelStackSlotCount / 2U) {
            next_capacity = kKernelStackSlotCount;
            break;
        }
        next_capacity *= 2U;
    }
    if (next_capacity < required ||
        next_capacity > UINT32_MAX / sizeof(Task)) return false;
    auto* next = static_cast<Task*>(
        pmm_heap_allocate(static_cast<uint64_t>(next_capacity) * sizeof(Task)));
    if (next == nullptr) return false;
    for (uint32_t i = 0U; i < next_capacity; ++i) {
        if (i < task_capacity) {
            next[i].saved_frame = tasks[i].saved_frame;
            next[i].stack_top = tasks[i].stack_top;
            for (uint32_t page = 0U; page < kKernelStackUsablePages; ++page)
                next[i].physical_pages[page] = tasks[i].physical_pages[page];
            next[i].mapped_pages = tasks[i].mapped_pages;
            next[i].state = tasks[i].state;
            next[i].suspended_from = tasks[i].suspended_from;
            next[i].generation = tasks[i].generation;
            next[i].entry = tasks[i].entry;
            next[i].context_entry = tasks[i].context_entry;
            next[i].context = tasks[i].context;
            next[i].process_handle = tasks[i].process_handle;
            next[i].user_rsp0 = tasks[i].user_rsp0;
        } else {
            next[i].saved_frame = nullptr;
            next[i].stack_top = 0U;
            for (uint32_t page = 0U; page < kKernelStackUsablePages; ++page)
                next[i].physical_pages[page] = 0U;
            next[i].mapped_pages = 0U;
            next[i].state = ThreadState::Free;
            next[i].suspended_from = ThreadState::Free;
            next[i].generation = 1U;
            next[i].entry = nullptr;
            next[i].context_entry = nullptr;
            next[i].context = 0U;
            next[i].process_handle = 0U;
            next[i].user_rsp0 = 0U;
        }
    }
    if (tasks != nullptr && !pmm_heap_release(tasks)) {
        (void)pmm_heap_release(next);
        return false;
    }
    tasks = next;
    task_capacity = next_capacity;
    return true;
}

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
    InterruptGuard guard;
    for (uint32_t slot = 0U; slot < task_capacity; ++slot) {
        const ThreadState state = tasks[slot].state;
        if (state == ThreadState::Ready || state == ThreadState::Running ||
            state == ThreadState::Suspended || state == ThreadState::Blocked) {
            return true;
        }
    }
    return false;
}

bool release_task_stack(Task& task, uint32_t slot) noexcept {
    if (slot >= kKernelStackSlotCount ||
        task.mapped_pages > kKernelStackUsablePages) return false;
    for (uint32_t page = 0U; page < task.mapped_pages; ++page) {
        const uint64_t frame = task.physical_pages[page];
        if (frame == 0U) continue;

        const uint64_t virtual_address = kernel_stack_usable_page(slot, page);
        uint64_t mapped_frame = 0U;
        if (vmm_translate_page(virtual_address, &mapped_frame, nullptr)) {
            if (mapped_frame != frame) return false;
            uint64_t unmapped_frame = 0U;
            if (!vmm_unmap_page(virtual_address, &unmapped_frame) ||
                unmapped_frame != frame) return false;
        }
        // If a previous attempt unmapped the page but failed to return its
        // frame to PMM, retry the physical release without unmapping twice.
        if (!pmm_free_page(frame)) return false;
        task.physical_pages[page] = 0U;
    }
    task.mapped_pages = 0U;
    task.stack_top = 0U;
    return true;
}

bool allocate_task_stack(Task& task, uint32_t slot) noexcept {
    if (slot >= task_capacity || kernel_stack_region_base(slot) == 0U) {
        return false;
    }
    task.mapped_pages = 0U;
    task.stack_top = kernel_stack_top(slot);
    for (uint32_t page = 0U; page < kKernelStackUsablePages; ++page) {
        task.physical_pages[page] = 0U;
    }
    for (uint32_t page = 0U; page < kKernelStackUsablePages; ++page) {
        const uint64_t physical = pmm_alloc_page_below(kDirectMapLimit);
        if (physical == 0U) {
            (void)release_task_stack(task, slot);
            return false;
        }
        task.physical_pages[page] = physical;
        ++task.mapped_pages;
        auto* memory = reinterpret_cast<uint64_t*>(physical);
        for (uint32_t word = 0U; word < 512U; ++word) {
            memory[word] = 0U;
        }
        if (!vmm_map_page(kernel_stack_usable_page(slot, page), physical,
                          vmm::kWritable | vmm::kNoExecute)) {
            (void)release_task_stack(task, slot);
            return false;
        }
    }
    return true;
}

void reap_terminated_threads(uint32_t running_slot) noexcept {
    const bool were_enabled = interrupts_disable();
    for (uint32_t slot = 0U; slot < task_capacity; ++slot) {
        Task& task = tasks[slot];
        if (slot == running_slot || task.state != ThreadState::Terminated) {
            continue;
        }
        if (!release_task_stack(task, slot)) {
            continue;
        }
        task.saved_frame = nullptr;
        task.entry = nullptr;
        task.context_entry = nullptr;
        task.context = 0U;
        task.process_handle = 0U;
        task.user_rsp0 = 0U;
        task.state = ThreadState::Free;
        task.suspended_from = ThreadState::Free;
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
    if (!decode_thread_handle(handle, task_capacity, &slot, &generation)) {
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
    task.suspended_from = ThreadState::Free;
    task.entry = entry;
    task.context_entry = nullptr;
    task.context = 0U;
    task.process_handle = 0U;
    task.user_rsp0 = 0U;
}

uint32_t choose_next_thread(uint32_t previous) noexcept {
    const uint32_t start = previous == kBootstrapIndex || task_capacity == 0U
        ? 0U : (previous + 1U) % task_capacity;
    for (uint32_t offset = 0U; offset < task_capacity; ++offset) {
        const uint32_t slot = (start + offset) % task_capacity;
        if (tasks[slot].state == ThreadState::Ready) {
            return slot;
        }
    }
    if (bootstrap_task.state == ThreadState::Ready ||
        bootstrap_task.state == ThreadState::Running) {
        return kBootstrapIndex;
    }
    if (previous < task_capacity &&
        tasks[previous].state == ThreadState::Ready) {
        return previous;
    }
    return kBootstrapIndex;
}

uint64_t stack_top_for(uint32_t index) noexcept {
    if(index==kBootstrapIndex)return bootstrap_stack_top();
    return tasks[index].user_rsp0==0U?tasks[index].stack_top:tasks[index].user_rsp0;
}

[[noreturn]] void task_exit() noexcept {
    const uint32_t index = current_index;
    if (index < task_capacity) {
        tasks[index].state = ThreadState::Terminated;
        tasks[index].suspended_from = ThreadState::Free;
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
void scheduler_growth_probe() noexcept {
    __atomic_add_fetch(&scheduler_growth_runs, 1ULL, __ATOMIC_RELAXED);
}

[[noreturn]] void task_trampoline() noexcept {
    TaskEntry entry = nullptr;
    ThreadContextEntry context_entry = nullptr;
    uint64_t context = 0U;
    {
        InterruptGuard guard;
        const uint32_t index = current_index;
        if (index >= task_capacity) {
            for (;;) __asm__ volatile("cli; hlt" : : : "memory");
        }
        entry = tasks[index].entry;
        context_entry = tasks[index].context_entry;
        context = tasks[index].context;
    }
    if (entry != nullptr) entry();
    if (context_entry != nullptr) context_entry(context);
    task_exit();
}
}

namespace {
uint64_t create_task(TaskEntry entry, ThreadContextEntry context_entry, uint64_t context) noexcept {
    if(entry==nullptr&&context_entry==nullptr)return 0U;
    const bool enabled=interrupts_disable();
    if(!ensure_task_capacity(task_capacity==0U?kInitialThreadCapacity:task_capacity)){
        interrupts_restore(enabled);return 0U;
    }
    uint32_t selected=task_capacity;
    for(uint32_t offset=0U;offset<task_capacity;++offset){
        const uint32_t slot=(next_slot_hint+offset)%task_capacity;
        if(tasks[slot].state==ThreadState::Free){selected=slot;break;}
    }
    if(selected==task_capacity){
        if(task_capacity>=kKernelStackSlotCount||
           !ensure_task_capacity(task_capacity+1U)){
            interrupts_restore(enabled);return 0U;
        }
        selected=task_capacity/2U;
    }
    Task& task=tasks[selected];
    if(task.generation==0U)task.generation=1U;
    if(!allocate_task_stack(task,selected)){
        task.state = task.mapped_pages == 0U ? ThreadState::Free : ThreadState::Terminated;
        interrupts_restore(enabled);
        return 0U;
    }
    prepare_task(task,entry);
    task.context_entry=context_entry;task.context=context;task.process_handle=0U;
    next_slot_hint=(selected+1U)%task_capacity;
    const uint64_t handle=make_thread_handle(selected,task.generation);
    interrupts_restore(enabled);return handle;
}
}
uint64_t thread_create(TaskEntry entry) noexcept {return create_task(entry,nullptr,0U);}
uint64_t thread_create_context(ThreadContextEntry entry,uint64_t context) noexcept {
 return create_task(nullptr,entry,context);
}
bool thread_terminate(uint64_t handle) noexcept {
    const bool were_enabled = interrupts_disable();
    uint32_t slot = 0U;
    const bool valid = valid_thread(handle, &slot);
    if (valid && tasks[slot].state != ThreadState::Terminated) {
        tasks[slot].state = ThreadState::Terminated;
        tasks[slot].suspended_from = ThreadState::Free;
    }
    interrupts_restore(were_enabled);
    return valid;
}

bool thread_suspend(uint64_t handle) noexcept {
    const bool were_enabled = interrupts_disable();
    uint32_t slot = 0U;
    const bool valid = valid_thread(handle, &slot);
    if (valid && tasks[slot].state == ThreadState::Suspended) {
        interrupts_restore(were_enabled);
        return true;
    }
    if (valid && (tasks[slot].state == ThreadState::Ready ||
                  tasks[slot].state == ThreadState::Running ||
                  tasks[slot].state == ThreadState::Blocked)) {
        tasks[slot].suspended_from = tasks[slot].state;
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
        tasks[slot].state = tasks[slot].suspended_from == ThreadState::Blocked
            ? ThreadState::Blocked : ThreadState::Ready;
        tasks[slot].suspended_from = ThreadState::Free;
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
    if (scheduler_active || current_index != kBootstrapIndex ||
        !ensure_task_capacity(kInitialThreadCapacity)) {
        interrupts_restore(were_enabled);
        return false;
    }
    for (uint32_t slot = 0U; slot < task_capacity; ++slot) {
        if (tasks[slot].state != ThreadState::Free ||
            tasks[slot].mapped_pages != 0U) {
            interrupts_restore(were_enabled);
            return false;
        }
        tasks[slot].saved_frame = nullptr;
        tasks[slot].stack_top = 0U;
        tasks[slot].entry = nullptr;
        tasks[slot].context_entry = nullptr;
        tasks[slot].context = 0U;
        tasks[slot].process_handle = 0U;
        tasks[slot].user_rsp0 = 0U;
        if (tasks[slot].generation == 0U) {
            tasks[slot].generation = 1U;
        }
    }
    bootstrap_task.saved_frame = nullptr;
    bootstrap_task.stack_top = bootstrap_stack_top();
    bootstrap_task.mapped_pages = 0U;
    bootstrap_task.state = ThreadState::Ready;
    bootstrap_task.entry = nullptr;
    bootstrap_task.context_entry = nullptr;
    bootstrap_task.context = 0U;
    bootstrap_task.process_handle = 0U;
    bootstrap_task.user_rsp0 = 0U;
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
        for (uint32_t slot = 0U; slot < task_capacity; ++slot) {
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
    if (handle == 0U) return false;
    lifecycle_probe_handle = handle;
    ThreadState state = ThreadState::Free;
    if (!thread_query(handle, &state) || state != ThreadState::Ready ||
        !thread_suspend(handle) ||
        !thread_query(handle, &state) || state != ThreadState::Suspended ||
        !thread_resume(handle) ||
        !thread_query(handle, &state) || state != ThreadState::Ready ||
        !thread_terminate(handle) ||
        !thread_query(handle, &state) || state != ThreadState::Terminated ||
        thread_resume(handle) || thread_suspend(handle)) return false;
    const uint64_t blocked_woken = thread_create(lifecycle_probe);
    uint32_t blocked_woken_slot = 0U;
    if (blocked_woken == 0U || !valid_thread(blocked_woken, &blocked_woken_slot)) return false;
    tasks[blocked_woken_slot].state = ThreadState::Blocked;
    if (!thread_suspend(blocked_woken) ||
        !thread_query(blocked_woken, &state) || state != ThreadState::Suspended ||
        !thread_wake(blocked_woken) ||
        !thread_query(blocked_woken, &state) || state != ThreadState::Suspended ||
        !thread_resume(blocked_woken) ||
        !thread_query(blocked_woken, &state) || state != ThreadState::Ready ||
        !thread_terminate(blocked_woken)) return false;

    const uint64_t blocked_wait = thread_create(lifecycle_probe);
    uint32_t blocked_wait_slot = 0U;
    if (blocked_wait == 0U || !valid_thread(blocked_wait, &blocked_wait_slot)) return false;
    tasks[blocked_wait_slot].state = ThreadState::Blocked;
    if (!thread_suspend(blocked_wait) ||
        !thread_resume(blocked_wait) ||
        !thread_query(blocked_wait, &state) || state != ThreadState::Blocked ||
        !thread_terminate(blocked_wait)) return false;

    for(uint32_t i=0U;i<20U;++i)
        if(thread_create(scheduler_growth_probe)==0U)return false;
    return true;
}

void scheduler_start() noexcept {
    bootstrap_task.state = ThreadState::Running;
    current_index = kBootstrapIndex;
    if (!tss_set_rsp0(bootstrap_stack_top())) {
        return;
    }
    scheduler_active = true;
    while (has_live_threads()) {
        __asm__ volatile("sti; hlt" : : : "memory");
        reap_terminated_threads(kBootstrapIndex);
        process_retry_pending_cleanup();
    }
    const bool were_enabled = interrupts_disable();
    scheduler_active = false;
    bootstrap_task.state = ThreadState::Running;
    interrupts_restore(were_enabled);
}

bool thread_wake(uint64_t handle) noexcept {
 const bool enabled=interrupts_disable();uint32_t slot=0U;
 const bool valid=valid_thread(handle,&slot);
 const bool ok=valid&&(tasks[slot].state==ThreadState::Blocked||
  (tasks[slot].state==ThreadState::Suspended&&tasks[slot].suspended_from==ThreadState::Blocked));
 if(ok){
  if(tasks[slot].state==ThreadState::Suspended)tasks[slot].suspended_from=ThreadState::Ready;
  else tasks[slot].state=ThreadState::Ready;
 }
 interrupts_restore(enabled);return ok;
}
bool scheduler_set_current_user_rsp0(uint64_t pointer) noexcept {
 const uint32_t slot=current_index;
 if(slot==kBootstrapIndex)return true;
  if(slot>=task_capacity)return false;
 const uint64_t low=kernel_stack_usable_base(slot),high=kernel_stack_top(slot);
 if(pointer<low||pointer>high||(pointer&0xFULL)!=0U)return false;
 tasks[slot].user_rsp0=pointer;return true;
}
bool scheduler_bind_current_process(uint64_t handle) noexcept {
 const uint32_t slot=current_index;
 if(slot>=task_capacity||tasks[slot].state!=ThreadState::Running)return false;
 if(!process_context_switch(handle))return false;
 tasks[slot].process_handle=handle;return true;
}
namespace {
bool activate_task_context(uint32_t slot) noexcept {
 return slot>=kBootstrapIndex?process_context_switch(0U):
        process_context_switch(tasks[slot].process_handle);
}
}
InterruptFrame* scheduler_block_current(InterruptFrame* frame) noexcept {
 if(!scheduler_active||frame==nullptr||current_index>=task_capacity||frame->rip<2U)return frame;
 const uint32_t previous=current_index;
 Task& outgoing=tasks[previous];
 if(outgoing.state!=ThreadState::Running)return frame;
 frame->rip-=2U;outgoing.saved_frame=frame;outgoing.state=ThreadState::Blocked;
 const uint32_t next=choose_next_thread(previous);
 Task& incoming=next==kBootstrapIndex?bootstrap_task:tasks[next];
 if((next!=kBootstrapIndex&&next>=task_capacity)||incoming.saved_frame==nullptr){
  outgoing.state=ThreadState::Running;return frame;
 }
 if(!tss_set_rsp0(stack_top_for(next))||!activate_task_context(next)){
  outgoing.state=ThreadState::Running;return frame;
 }
 incoming.state=ThreadState::Running;current_index=next;
 __atomic_add_fetch(&context_switches,1ULL,__ATOMIC_RELAXED);
 return incoming.saved_frame;
}
InterruptFrame* scheduler_yield_current(InterruptFrame* frame) noexcept {
 if(!scheduler_active||frame==nullptr||current_index>=task_capacity)return frame;
 const uint32_t previous=current_index;
 Task& outgoing=tasks[previous];
 if(outgoing.state!=ThreadState::Running)return frame;
 outgoing.saved_frame=frame;
 outgoing.state=ThreadState::Ready;
 const uint32_t next=choose_next_thread(previous);
 if(next!=kBootstrapIndex&&next>=task_capacity){
  outgoing.state=ThreadState::Running;
  return frame;
 }
 Task& incoming=next==kBootstrapIndex?bootstrap_task:tasks[next];
 if(incoming.saved_frame==nullptr){
  outgoing.state=ThreadState::Running;
  return frame;
 }
 if(next!=previous){
  const uint64_t previous_stack=stack_top_for(previous);
  if(!tss_set_rsp0(stack_top_for(next))){
   outgoing.state=ThreadState::Running;
   return frame;
  }
  if(!activate_task_context(next)){
   (void)tss_set_rsp0(previous_stack);
   (void)activate_task_context(previous);
   outgoing.state=ThreadState::Running;
   return frame;
  }
 }
 incoming.state=ThreadState::Running;
 current_index=next;
 if(next!=previous)__atomic_add_fetch(&context_switches,1ULL,__ATOMIC_RELAXED);
 return incoming.saved_frame;
}
InterruptFrame* scheduler_timer_interrupt(InterruptFrame* frame) noexcept {
 scheduler_tick();if(!scheduler_active||frame==nullptr)return frame;
 const uint32_t previous=current_index;
 if(previous!=kBootstrapIndex&&previous>=task_capacity)return frame;
 Task& outgoing=previous==kBootstrapIndex?bootstrap_task:tasks[previous];
 if(outgoing.state==ThreadState::Running||outgoing.state==ThreadState::Suspended||
    outgoing.state==ThreadState::Blocked){
  outgoing.saved_frame=frame;
  if(outgoing.state==ThreadState::Running)outgoing.state=ThreadState::Ready;
 }
 const uint32_t next=choose_next_thread(previous);
 if(next!=kBootstrapIndex&&next>=task_capacity){
  if(outgoing.state==ThreadState::Ready)outgoing.state=ThreadState::Running;
  return frame;
 }
 Task& incoming=next==kBootstrapIndex?bootstrap_task:tasks[next];
 if(incoming.saved_frame==nullptr){
  if(outgoing.state==ThreadState::Ready)outgoing.state=ThreadState::Running;
  return frame;
 }
 if(next!=previous&&(!tss_set_rsp0(stack_top_for(next))||!activate_task_context(next))){
  if(outgoing.state==ThreadState::Ready)outgoing.state=ThreadState::Running;
  return frame;
 }
 incoming.state=ThreadState::Running;current_index=next;
 if(next!=previous)__atomic_add_fetch(&context_switches,1ULL,__ATOMIC_RELAXED);
 return incoming.saved_frame;
}
uint64_t scheduler_context_switch_count() noexcept {
 return __atomic_load_n(&context_switches,__ATOMIC_RELAXED);
}
bool scheduler_self_test() noexcept {
    ThreadState state = ThreadState::Free;
    const bool probe_reaped = lifecycle_probe_handle != 0U &&
        !thread_query(lifecycle_probe_handle, &state);
    return all_test_tasks_done() && probe_reaped &&
           __atomic_load_n(&task_a_runs, __ATOMIC_RELAXED) > 0U &&
           __atomic_load_n(&task_b_runs, __ATOMIC_RELAXED) > 0U &&
           __atomic_load_n(&lifecycle_probe_runs, __ATOMIC_RELAXED) == 0U &&
           __atomic_load_n(&scheduler_growth_runs, __ATOMIC_RELAXED) == 20U &&
           __atomic_load_n(&context_switches, __ATOMIC_RELAXED) >= 4U;
}
}

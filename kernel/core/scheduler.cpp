#include "sosos/kernel.hpp"

namespace sosos {
namespace {
constexpr uint32_t kTaskCount = 2U;
constexpr uint32_t kBootstrapIndex = kTaskCount;
constexpr uint32_t kStackSize = 8192U;
constexpr uint64_t kTaskQuantumTicks = 3U;

enum class State : uint8_t { Ready, Running, Done };
using TaskEntry = void (*)() noexcept;

struct Task {
    InterruptFrame* volatile saved_frame;
    alignas(16) uint8_t stack[kStackSize];
    volatile State state;
    TaskEntry entry;
};

Task tasks[kTaskCount + 1U];
volatile uint32_t current_index = kBootstrapIndex;
volatile bool scheduler_active = false;
uint64_t task_a_runs = 0U;
uint64_t task_b_runs = 0U;
uint64_t context_switches = 0U;

bool all_test_tasks_done() noexcept {
    return tasks[0].state == State::Done && tasks[1].state == State::Done;
}

[[noreturn]] void task_exit() noexcept {
    const uint32_t index = current_index;
    if (index < kTaskCount) tasks[index].state = State::Done;
    for (;;) __asm__ volatile("sti; hlt" : : : "memory");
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

[[noreturn]] void task_trampoline() noexcept {
    const uint32_t index = current_index;
    if (index >= kTaskCount) {
        for (;;) __asm__ volatile("cli; hlt" : : : "memory");
    }
    const TaskEntry entry = tasks[index].entry;
    if (entry != nullptr) entry();
    task_exit();
}

void prepare_task(Task& task, TaskEntry entry) noexcept {
    uintptr_t stack_top = reinterpret_cast<uintptr_t>(task.stack + kStackSize);
    stack_top &= ~static_cast<uintptr_t>(0xFU);
    stack_top -= 8U;
    auto* frame = reinterpret_cast<InterruptFrame*>(stack_top - sizeof(InterruptFrame));
    *frame = InterruptFrame{};
    frame->vector = 32U;
    frame->rip = reinterpret_cast<uint64_t>(&task_trampoline);
    frame->cs = 0x18U;
    frame->rflags = 0x202U;
    frame->rsp = stack_top;
    frame->ss = 0x20U;
    task.saved_frame = frame;
    task.state = State::Ready;
    task.entry = entry;
}

uint32_t choose_next_task(uint32_t previous) noexcept {
    if (previous == kBootstrapIndex) {
        if (tasks[0].state == State::Ready) return 0U;
        if (tasks[1].state == State::Ready) return 1U;
    } else {
        const uint32_t other = previous ^ 1U;
        if (tasks[other].state == State::Ready) return other;
        if (tasks[previous].state == State::Ready) return previous;
    }

    if (tasks[kBootstrapIndex].state == State::Ready ||
        tasks[kBootstrapIndex].state == State::Running) {
        return kBootstrapIndex;
    }
    return previous;
}
}

void scheduler_init() noexcept {
    prepare_task(tasks[0], task_a);
    prepare_task(tasks[1], task_b);
    tasks[kBootstrapIndex].saved_frame = nullptr;
    tasks[kBootstrapIndex].state = State::Ready;
    tasks[kBootstrapIndex].entry = nullptr;
    current_index = kBootstrapIndex;
    scheduler_active = false;
    __atomic_store_n(&task_a_runs, 0ULL, __ATOMIC_RELAXED);
    __atomic_store_n(&task_b_runs, 0ULL, __ATOMIC_RELAXED);
    __atomic_store_n(&context_switches, 0ULL, __ATOMIC_RELAXED);
}

void scheduler_start() noexcept {
    tasks[kBootstrapIndex].state = State::Running;
    current_index = kBootstrapIndex;
    scheduler_active = true;
    while (!all_test_tasks_done()) {
        __asm__ volatile("sti; hlt" : : : "memory");
    }
    scheduler_active = false;
}

InterruptFrame* scheduler_timer_interrupt(InterruptFrame* frame) noexcept {
    scheduler_tick();
    if (!scheduler_active || frame == nullptr) return frame;

    const uint32_t previous = current_index;
    if (previous > kBootstrapIndex) return frame;

    Task& outgoing = tasks[previous];
    if (outgoing.state == State::Running) {
        outgoing.saved_frame = frame;
        outgoing.state = State::Ready;
    }

    const uint32_t next = choose_next_task(previous);
    if (next > kBootstrapIndex) return frame;
    Task& incoming = tasks[next];
    if (incoming.saved_frame == nullptr) return frame;

    incoming.state = State::Running;
    current_index = next;
    if (next != previous) {
        __atomic_add_fetch(&context_switches, 1ULL, __ATOMIC_RELAXED);
    }
    return incoming.saved_frame;
}

bool scheduler_self_test() noexcept {
    return all_test_tasks_done() &&
           __atomic_load_n(&task_a_runs, __ATOMIC_RELAXED) > 0U &&
           __atomic_load_n(&task_b_runs, __ATOMIC_RELAXED) > 0U &&
           __atomic_load_n(&context_switches, __ATOMIC_RELAXED) >= 4U;
}
}

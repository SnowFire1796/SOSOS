#include "sosos/kernel.hpp"
namespace sosos {
namespace {
constexpr uint32_t kTaskCount = 2;
constexpr uint32_t kStackSize = 8192;
enum class State : uint8_t { Ready, Running, Done };
struct Task { uint64_t* rsp; alignas(16) uint8_t stack[kStackSize]; State state; uint64_t runs; };
Task tasks[kTaskCount];
Task bootstrap{};
Task* current = &bootstrap;
uint64_t* bootstrap_rsp = nullptr;
volatile uint64_t task_a_runs = 0;
volatile uint64_t task_b_runs = 0;
[[noreturn]] void task_exit() noexcept { current->state = State::Done; scheduler_yield(); for (;;) __asm__ volatile("pause"); }
void task_a() noexcept { for (uint32_t i=0; i<8; ++i) { __atomic_add_fetch(&task_a_runs, 1ULL, __ATOMIC_RELAXED); scheduler_yield(); } while (timer_ticks() < 3U) __asm__ volatile("pause"); task_exit(); }
void task_b() noexcept { for (uint32_t i=0; i<8; ++i) { __atomic_add_fetch(&task_b_runs, 1ULL, __ATOMIC_RELAXED); scheduler_yield(); } while (timer_ticks() < 3U) __asm__ volatile("pause"); task_exit(); }
void task_trampoline() noexcept { current->state = State::Running; if (current == &tasks[0]) task_a(); else task_b(); }
void prepare(Task& task, void (*entry)()) noexcept {
    uintptr_t top = reinterpret_cast<uintptr_t>(task.stack + kStackSize);
    top &= ~static_cast<uintptr_t>(0xFU);
    top -= 8U;
    auto* sp = reinterpret_cast<uint64_t*>(top);
    *--sp = reinterpret_cast<uint64_t>(entry);
    for (uint32_t i=0; i<6; ++i) *--sp = 0;
    task.rsp = sp; task.state = State::Ready; task.runs = 0;
}
Task* next_ready() noexcept {
    if (current == &bootstrap) return tasks[0].state == State::Ready ? &tasks[0] : (tasks[1].state == State::Ready ? &tasks[1] : &bootstrap);
    const uint32_t index = current == &tasks[0] ? 0U : 1U;
    const uint32_t other = index ^ 1U;
    if (tasks[other].state == State::Ready) return &tasks[other];
    if (tasks[index].state == State::Ready) return &tasks[index];
    if (tasks[0].state != State::Done) return &tasks[0];
    if (tasks[1].state != State::Done) return &tasks[1];
    return &bootstrap;
}
}
void scheduler_init() noexcept { prepare(tasks[0], task_trampoline); prepare(tasks[1], task_trampoline); current = &bootstrap; }
void scheduler_start() noexcept { scheduler_yield(); }
bool scheduler_self_test() noexcept { return __atomic_load_n(&task_a_runs, __ATOMIC_RELAXED) == 8U && __atomic_load_n(&task_b_runs, __ATOMIC_RELAXED) == 8U; }
void scheduler_yield() noexcept {
    Task* previous = current;
    Task* next = next_ready();
    if (next == &bootstrap) {
        current = &bootstrap;
        if (previous != &bootstrap) context_switch(&previous->rsp, bootstrap_rsp);
        return;
    }
    if (previous != &bootstrap && previous->state == State::Running) previous->state = State::Ready;
    next->state = State::Running;
    current = next;
    if (previous == &bootstrap) context_switch(&bootstrap_rsp, next->rsp);
    else context_switch(&previous->rsp, next->rsp);
}
}

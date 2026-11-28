#ifndef SOSOS_INTERRUPT_FRAME_HPP
#define SOSOS_INTERRUPT_FRAME_HPP

#include <stddef.h>
#include <stdint.h>

namespace sosos {
// Exact stack layout produced by irq_common after the CPU's same-privilege
// RIP/CS/RFLAGS frame and the stub's vector number have been pushed.
struct InterruptFrame {
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t r11;
    uint64_t r10;
    uint64_t r9;
    uint64_t r8;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t rbp;
    uint64_t rbx;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t rax;
    uint64_t vector;
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
};

static_assert(sizeof(InterruptFrame) == 21U * sizeof(uint64_t));
static_assert(offsetof(InterruptFrame, vector) == 15U * sizeof(uint64_t));
static_assert(offsetof(InterruptFrame, rip) == 16U * sizeof(uint64_t));
static_assert(offsetof(InterruptFrame, cs) == 17U * sizeof(uint64_t));
static_assert(offsetof(InterruptFrame, rflags) == 18U * sizeof(uint64_t));
static_assert(offsetof(InterruptFrame, rsp) == 19U * sizeof(uint64_t));
static_assert(offsetof(InterruptFrame, ss) == 20U * sizeof(uint64_t));
}

#endif

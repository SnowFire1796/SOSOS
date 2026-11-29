#ifndef SOSOS_SYSCALL_HPP
#define SOSOS_SYSCALL_HPP
#include "sosos/interrupt_frame.hpp"
namespace sosos {
InterruptFrame* syscall_dispatch(InterruptFrame* frame) noexcept;
}
#endif

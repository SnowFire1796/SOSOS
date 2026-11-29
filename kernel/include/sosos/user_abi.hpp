#ifndef SOSOS_USER_ABI_HPP
#define SOSOS_USER_ABI_HPP

#include <stdint.h>

namespace sosos::user_abi {

inline constexpr uint32_t kVersion = 1U;
inline constexpr uint64_t kUserAddressMin = 0x0000000000010000ULL;
inline constexpr uint64_t kUserAddressMax = 0x00007FFFFFFFFFFFULL;
inline constexpr uint64_t kSyscallCount = 3ULL;

// Stable v1 syscall numbers. Dispatch remains disabled until isolated user
// address spaces and a validated privilege-transition path are available.
enum class Syscall : uint64_t {
    Exit = 0U,
    Yield = 1U,
    ConsoleWrite = 2U
};

// Syscall instruction register contract:
// RAX=number, RDI/RSI/RDX/R10/R8/R9=arguments, RAX=return value.
// RCX and R11 are clobbered by SYSCALL/SYSRET.
struct SyscallFrame {
    uint64_t number;
    uint64_t arg0;
    uint64_t arg1;
    uint64_t arg2;
    uint64_t arg3;
    uint64_t arg4;
    uint64_t arg5;
};

struct ReturnContext {
    uint64_t instruction_pointer;
    uint64_t stack_pointer;
    uint64_t rflags;
};

inline constexpr uint64_t kRflagsCarry = 1ULL << 0U;
inline constexpr uint64_t kRflagsParity = 1ULL << 2U;
inline constexpr uint64_t kRflagsAdjust = 1ULL << 4U;
inline constexpr uint64_t kRflagsZero = 1ULL << 6U;
inline constexpr uint64_t kRflagsSign = 1ULL << 7U;
inline constexpr uint64_t kRflagsOverflow = 1ULL << 11U;
inline constexpr uint64_t kRflagsInterruptEnable = 1ULL << 9U;
inline constexpr uint64_t kRflagsReservedOne = 1ULL << 1U;
inline constexpr uint64_t kUserRflagsArithmeticMask =
    kRflagsCarry | kRflagsParity | kRflagsAdjust |
    kRflagsZero | kRflagsSign | kRflagsOverflow;

constexpr bool is_user_address(uint64_t address) noexcept {
    return address >= kUserAddressMin && address <= kUserAddressMax;
}

// A zero-length range performs no memory access; null is accepted only in
// that case. Non-empty ranges must fit wholly inside the user address window.
constexpr bool is_user_range(uint64_t address, uint64_t size) noexcept {
    if (size == 0U) {
        return address == 0U || is_user_address(address);
    }
    if (!is_user_address(address)) {
        return false;
    }
    return size - 1U <= kUserAddressMax - address;
}

constexpr uint64_t sanitize_user_rflags(uint64_t flags) noexcept {
    return (flags & kUserRflagsArithmeticMask) |
           kRflagsInterruptEnable | kRflagsReservedOne;
}

constexpr bool valid_return_context(const ReturnContext& context) noexcept {
    return is_user_address(context.instruction_pointer) &&
           is_user_address(context.stack_pointer) &&
           (context.stack_pointer & 0xFULL) == 0U;
}

constexpr bool is_known_syscall(uint64_t number) noexcept {
    return number < kSyscallCount;
}

static_assert(sizeof(SyscallFrame) == 7U * sizeof(uint64_t));
static_assert(__builtin_offsetof(SyscallFrame, number) == 0U);
static_assert(__builtin_offsetof(SyscallFrame, arg0) == 8U);
static_assert(__builtin_offsetof(SyscallFrame, arg5) == 48U);
static_assert(sizeof(ReturnContext) == 3U * sizeof(uint64_t));

} // namespace sosos::user_abi

#endif

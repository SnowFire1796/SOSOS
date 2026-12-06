#include "sosos/user_abi.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>

int main() {
    using namespace sosos::user_abi;

    if (!is_user_address(kUserAddressMin) ||
        !is_user_address(kUserAddressMax) ||
        is_user_address(0U) ||
        is_user_address(kUserAddressMin - 1U) ||
        is_user_address(kUserAddressMax + 1U)) {
        return EXIT_FAILURE;
    }

    if (!is_user_range(kUserAddressMin, 1U) ||
        !is_user_range(kUserAddressMax, 1U) ||
        !is_user_range(kUserAddressMax - 15U, 16U) ||
        is_user_range(kUserAddressMax, 2U) ||
        is_user_range(kUserAddressMin - 1U, 1U) ||
        is_user_range(std::numeric_limits<uint64_t>::max() - 3U, 8U) ||
        !is_user_range(0U, 0U) ||
        !is_user_range(kUserAddressMin, 0U)) {
        return EXIT_FAILURE;
    }

    const uint64_t unsafe_flags = ~0ULL;
    const uint64_t safe_flags = sanitize_user_rflags(unsafe_flags);
    if ((safe_flags & (kRflagsInterruptEnable | kRflagsReservedOne)) !=
            (kRflagsInterruptEnable | kRflagsReservedOne) ||
        (safe_flags & ~ (kUserRflagsArithmeticMask |
                         kRflagsInterruptEnable |
                         kRflagsReservedOne)) != 0U) {
        return EXIT_FAILURE;
    }

    const ReturnContext valid{kUserAddressMin, kUserAddressMax & ~0xFULL, 0U};
    const ReturnContext bad_rip{0x0000800000000000ULL, valid.stack_pointer, 0U};
    const ReturnContext bad_rsp{valid.instruction_pointer, 0x10001ULL, 0U};
    if (!valid_return_context(valid) ||
        valid_return_context(bad_rip) ||
        valid_return_context(bad_rsp)) {
        return EXIT_FAILURE;
    }

    if (!is_known_syscall(static_cast<uint64_t>(Syscall::Exit)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ConsoleWrite)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::IpcSend)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::IpcReceive)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::WaitProcess)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::IpcTransfer)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ReapProcess)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ProcessSpawn)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::IpcSendTimed)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::IpcReceiveTimed)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::IpcCancel)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ProcessSpawnSos)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::EndpointCreate)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ProcessGetId)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ProcessStatus)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ConsoleRead)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ProcessList)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::StorageGrant)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::BlockInfo)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::BlockRead)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::BlockWrite)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::BlockFlush)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ProcessSelfId)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::InputGrant)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::KeyboardRead)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::IpcRevoke)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::MouseRead)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::SharedCreate)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::SharedMap)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::SharedRevoke)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::SharedInfo)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::SharedGrant)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ProcessAlive)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::DisplayGrant)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::DisplayInfo)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::DisplayPresent)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::SharedPin)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::SharedUnpin)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::IdentitySetUser)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ProcessSpawnSosSuspended)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ProcessResume)) ||
        !is_known_syscall(static_cast<uint64_t>(Syscall::ProcessTerminate)) ||
        is_known_syscall(kSyscallCount)) {
        return EXIT_FAILURE;
    }

    std::cout << "PASS: user ABI v1 bounds, overflow, RFLAGS, return context, and syscall IDs\n";
    return EXIT_SUCCESS;
}

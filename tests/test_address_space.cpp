#include "sosos/address_space.hpp"
#include <cstdlib>
#include <iostream>

int main() {
    using namespace sosos::address_space;
    if (valid_user_address(0U) ||
        valid_user_address(kUserAddressStart - 1U) ||
        !valid_user_address(kUserAddressStart) ||
        !valid_user_address(kUserAddressLimit - 1U) ||
        valid_user_address(kUserAddressLimit)) {
        return EXIT_FAILURE;
    }

    HandleParts parts{99U, 99U};
    const uint64_t handle = make_handle(3U, 7U);
    if (handle == 0ULL || !decode_handle(handle, &parts) ||
        parts.slot != 3U || parts.generation != 7U) {
        return EXIT_FAILURE;
    }

    if (make_handle(kAddressSpaceCapacity, 1U) != 0ULL ||
        make_handle(0U, 0U) != 0ULL ||
        decode_handle(0ULL, &parts) ||
        decode_handle(make_handle(0U, 1U), nullptr) ||
        decode_handle(make_handle(kAddressSpaceCapacity, 1U), &parts) ||
        decode_handle(1ULL, &parts)) {
        return EXIT_FAILURE;
    }

    const uint64_t recycled = make_handle(3U, 8U);
    if (recycled == handle || !decode_handle(recycled, &parts) ||
        parts.slot != 3U || parts.generation != 8U) {
        return EXIT_FAILURE;
    }

    std::cout << "PASS: address-space user range and generation-tagged handles\n";
    return EXIT_SUCCESS;
}

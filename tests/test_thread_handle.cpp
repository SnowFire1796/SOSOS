#include "sosos/thread_handle.hpp"
#include <cstdlib>
#include <iostream>

int main() {
    using namespace sosos;
    uint32_t slot = 99U;
    uint32_t generation = 99U;
    const uint64_t handle = make_thread_handle(7U, 3U);
    if (handle == 0ULL ||
        !decode_thread_handle(handle, 16U, &slot, &generation) ||
        slot != 7U || generation != 3U) {
        return EXIT_FAILURE;
    }
    if (decode_thread_handle(0ULL, 16U, &slot, &generation) ||
        decode_thread_handle(make_thread_handle(16U, 1U), 16U,
                             &slot, &generation) ||
        decode_thread_handle(make_thread_handle(0U, 0U), 16U,
                             &slot, &generation) ||
        decode_thread_handle(handle, 16U, nullptr, &generation) ||
        decode_thread_handle(handle, 16U, &slot, nullptr)) {
        return EXIT_FAILURE;
    }
    const uint64_t recycled = make_thread_handle(7U, 4U);
    if (recycled == handle ||
        !decode_thread_handle(recycled, 16U, &slot, &generation) ||
        slot != 7U || generation != 4U) {
        return EXIT_FAILURE;
    }
    std::cout << "PASS: generation-tagged thread handles reject invalid and stale IDs\n";
    return EXIT_SUCCESS;
}

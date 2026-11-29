#ifndef SOSOS_THREAD_HANDLE_HPP
#define SOSOS_THREAD_HANDLE_HPP
#include <stdint.h>

namespace sosos {
struct ThreadHandleParts {
    uint32_t slot;
    uint32_t generation;
};

constexpr uint64_t make_thread_handle(uint32_t slot,
                                     uint32_t generation) noexcept {
    return generation == 0U ? 0ULL
        : (static_cast<uint64_t>(generation) << 32U) |
          (static_cast<uint64_t>(slot) + 1ULL);
}

constexpr bool decode_thread_handle(uint64_t handle, uint32_t capacity,
                                    uint32_t* slot,
                                    uint32_t* generation) noexcept {
    const uint32_t encoded_slot = static_cast<uint32_t>(handle & 0xFFFFFFFFULL);
    const uint32_t encoded_generation =
        static_cast<uint32_t>(handle >> 32U);
    if (handle == 0ULL || encoded_slot == 0U ||
        encoded_slot > capacity || encoded_generation == 0U ||
        slot == nullptr || generation == nullptr) {
        return false;
    }
    *slot = encoded_slot - 1U;
    *generation = encoded_generation;
    return true;
}
}
#endif

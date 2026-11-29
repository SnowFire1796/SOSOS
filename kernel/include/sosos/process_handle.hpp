#ifndef SOSOS_PROCESS_HANDLE_HPP
#define SOSOS_PROCESS_HANDLE_HPP
#include <stdint.h>
namespace sosos {
constexpr uint64_t make_process_handle(uint32_t slot, uint32_t generation) noexcept {
    return generation == 0U ? 0ULL : (static_cast<uint64_t>(generation) << 32U) | (static_cast<uint64_t>(slot) + 1ULL);
}
constexpr bool decode_process_handle(uint64_t handle, uint32_t capacity, uint32_t* slot, uint32_t* generation) noexcept {
    const uint32_t encoded = static_cast<uint32_t>(handle);
    const uint32_t gen = static_cast<uint32_t>(handle >> 32U);
    if (handle == 0ULL || encoded == 0U || encoded > capacity || gen == 0U || slot == nullptr || generation == nullptr) return false;
    *slot = encoded - 1U; *generation = gen; return true;
}
}
#endif

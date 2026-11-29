#ifndef SOSOS_ADDRESS_SPACE_HPP
#define SOSOS_ADDRESS_SPACE_HPP

#include <stdint.h>

namespace sosos::address_space {
// User mappings occupy PDPT slots 1..255. Slot 0 and slot 256 are
// reserved for shared supervisor kernel mappings.
inline constexpr uint64_t kUserAddressStart = 0x0000000040000000ULL;
inline constexpr uint64_t kUserAddressLimit = 0x0000004000000000ULL;
inline constexpr uint16_t kKernelIdentityPdptIndex = 0U;
inline constexpr uint16_t kKernelStackPdptIndex = 256U;
inline constexpr uint32_t kAddressSpaceCapacity = 8U;

struct HandleParts {
    uint32_t slot;
    uint32_t generation;
};

constexpr bool valid_user_address(uint64_t address) noexcept {
    return address >= kUserAddressStart && address < kUserAddressLimit;
}

constexpr uint64_t make_handle(uint32_t slot, uint32_t generation) noexcept {
    return slot < kAddressSpaceCapacity && generation != 0U
        ? (static_cast<uint64_t>(generation) << 32U) |
          (static_cast<uint64_t>(slot) + 1ULL)
        : 0ULL;
}

constexpr bool decode_handle(uint64_t handle, HandleParts* parts) noexcept {
    const uint32_t encoded_slot = static_cast<uint32_t>(handle & 0xFFFFFFFFULL);
    const uint32_t generation = static_cast<uint32_t>(handle >> 32U);
    if (handle == 0ULL || encoded_slot == 0U ||
        encoded_slot > kAddressSpaceCapacity || generation == 0U ||
        parts == nullptr) {
        return false;
    }
    parts->slot = encoded_slot - 1U;
    parts->generation = generation;
    return true;
}

static_assert(kUserAddressStart == (1ULL << 30U));
static_assert(kUserAddressLimit == (256ULL << 30U));
static_assert(kKernelStackPdptIndex == 256U);
static_assert(!valid_user_address(kUserAddressStart - 1U));
static_assert(valid_user_address(kUserAddressStart));
static_assert(!valid_user_address(kUserAddressLimit));
}

#endif

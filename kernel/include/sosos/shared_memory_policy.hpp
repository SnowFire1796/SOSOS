#ifndef SOSOS_SHARED_MEMORY_POLICY_HPP
#define SOSOS_SHARED_MEMORY_POLICY_HPP
#include <stdint.h>
namespace sosos::shared_memory {
// A live mapping is the durable proof of access: owner creation is not enough
// to pin an object in an address space that has not mapped it.
constexpr bool pin_authorized(uint32_t caller_pid,bool has_mapping) noexcept {
    return caller_pid!=0U&&has_mapping;
}
}
#endif

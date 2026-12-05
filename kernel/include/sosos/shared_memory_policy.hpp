#ifndef SOSOS_SHARED_MEMORY_POLICY_HPP
#define SOSOS_SHARED_MEMORY_POLICY_HPP
#include <stdint.h>
namespace sosos::shared_memory {
constexpr bool pin_authorized(uint32_t owner_pid,uint32_t caller_pid,
                              bool has_mapping) noexcept {
    return caller_pid!=0U&&(owner_pid==caller_pid||has_mapping);
}
}
#endif

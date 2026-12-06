#ifndef SOSOS_ATA_FLUSH_POLICY_HPP
#define SOSOS_ATA_FLUSH_POLICY_HPP
#include <stdint.h>
namespace sosos::storage::ata {
struct FlushPolicy { bool flush_cache; bool flush_cache_ext; bool write_cache_disabled; };
// IDENTIFY words 82-84 and 85-87 are meaningful only when words 83 and 87
// carry the ATA-defined 01b validity indicator.
constexpr FlushPolicy decode_flush_policy(uint16_t command_supported,
                                          uint16_t command_supported_ext,
                                          uint16_t command_enabled,
                                          uint16_t command_enabled_ext) noexcept {
    const bool supported_valid = (command_supported_ext & 0xC000U) == 0x4000U;
    const bool enabled_valid = (command_enabled_ext & 0xC000U) == 0x4000U;
    return {
        supported_valid && (command_supported & 0x1000U) != 0U,
        supported_valid && (command_supported_ext & 0x1000U) != 0U,
        enabled_valid && (command_enabled & 0x0020U) == 0U
    };
}
}
#endif

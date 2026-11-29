#ifndef SOSOS_ADDRESS_SPACE_HPP
#define SOSOS_ADDRESS_SPACE_HPP
#include <stdint.h>
namespace sosos::memory {
inline constexpr uint64_t kPageSize = 4096ULL;
inline constexpr uint64_t kUserMin = 0x10000ULL;
inline constexpr uint64_t kUserMax = 0x00007FFFFFFFFFFFULL;
enum class MappingAccess : uint8_t { ReadOnly, ReadWrite, ReadExecute };
struct Mapping { uint64_t virtual_base; uint64_t physical_base; uint64_t page_count; MappingAccess access; };
constexpr bool aligned(uint64_t value) noexcept { return (value & (kPageSize - 1ULL)) == 0ULL; }
constexpr bool user_range(uint64_t base, uint64_t length) noexcept {
    if (length == 0ULL) return base == 0ULL || (base >= kUserMin && base <= kUserMax);
    return base >= kUserMin && base <= kUserMax && length - 1ULL <= kUserMax - base;
}
constexpr bool valid_user_mapping(const Mapping& m) noexcept {
    if (!aligned(m.virtual_base) || !aligned(m.physical_base) || m.page_count == 0ULL) return false;
    if (m.page_count > UINT64_MAX / kPageSize) return false;
    const uint64_t bytes = m.page_count * kPageSize;
    if (!user_range(m.virtual_base, bytes) || m.physical_base > UINT64_MAX - (bytes - 1ULL)) return false;
    return m.access == MappingAccess::ReadOnly || m.access == MappingAccess::ReadWrite ||
           m.access == MappingAccess::ReadExecute;
}
constexpr bool overlaps(const Mapping& a, const Mapping& b) noexcept {
    if (!valid_user_mapping(a) || !valid_user_mapping(b)) return true;
    const uint64_t a_end = a.virtual_base + a.page_count * kPageSize;
    const uint64_t b_end = b.virtual_base + b.page_count * kPageSize;
    return a.virtual_base < b_end && b.virtual_base < a_end;
}
}
#endif

#ifndef SOSOS_TSS_HPP
#define SOSOS_TSS_HPP

#include <stddef.h>
#include <stdint.h>

namespace sosos {
constexpr uint16_t kKernelCodeSelector = 0x18U;
constexpr uint16_t kKernelDataSelector = 0x20U;
constexpr uint16_t kUserCodeSelector = 0x2BU;
constexpr uint16_t kUserDataSelector = 0x33U;
constexpr uint16_t kTssSelector = 0x38U;
constexpr uint32_t kTssGdtIndex = 7U;

constexpr uint64_t kUserCodeDescriptor = 0x00AFFA000000FFFFULL;
constexpr uint64_t kUserDataDescriptor = 0x00CFF2000000FFFFULL;

struct __attribute__((packed)) Tss64 {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist1;
    uint64_t ist2;
    uint64_t ist3;
    uint64_t ist4;
    uint64_t ist5;
    uint64_t ist6;
    uint64_t ist7;
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
};

struct TssDescriptorWords {
    uint64_t low;
    uint64_t high;
};

constexpr TssDescriptorWords make_tss_descriptor(uint64_t base,
                                                  uint32_t limit) noexcept {
    const uint64_t low =
        (static_cast<uint64_t>(limit) & 0xFFFFULL) |
        ((base & 0xFFFFFFULL) << 16U) |
        (0x89ULL << 40U) |
        ((static_cast<uint64_t>(limit) & 0xF0000ULL) << 32U) |
        (((base >> 24U) & 0xFFULL) << 56U);
    return {low, base >> 32U};
}

constexpr uint64_t tss_descriptor_base(TssDescriptorWords descriptor) noexcept {
    return ((descriptor.low >> 16U) & 0xFFFFFFULL) |
           (((descriptor.low >> 56U) & 0xFFULL) << 24U) |
           (descriptor.high << 32U);
}

constexpr uint32_t tss_descriptor_limit(TssDescriptorWords descriptor) noexcept {
    return static_cast<uint32_t>((descriptor.low & 0xFFFFULL) |
                                 (((descriptor.low >> 48U) & 0xFULL) << 16U));
}

static_assert(sizeof(Tss64) == 104U);
static_assert(offsetof(Tss64, rsp0) == 4U);
static_assert(offsetof(Tss64, ist1) == 36U);
static_assert(offsetof(Tss64, ist7) == 84U);
static_assert(offsetof(Tss64, iomap_base) == 102U);
static_assert(kUserCodeSelector == 0x2BU);
static_assert(kUserDataSelector == 0x33U);
static_assert(kTssSelector == 0x38U);
}

#endif

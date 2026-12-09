#ifndef SOSOS_SOS_IMAGE_HPP
#define SOSOS_SOS_IMAGE_HPP
#include <stdint.h>

namespace sosos::sos_image {
inline constexpr uint16_t kVersion = 1U;
inline constexpr uint16_t kMachineX86_64 = 0x003EU;
inline constexpr uint32_t kAbiVersion = 1U;
inline constexpr uint64_t kPageSize = 4096ULL;
inline constexpr uint32_t kMaxImageBytes = 262144U;
inline constexpr uint32_t kMaxTextBytes = 24U * 4096U;
inline constexpr uint32_t kMaxRodataBytes = 40U * 4096U;
inline constexpr uint32_t kMaxDataAndBssBytes = 16U * 4096U;
inline constexpr uint16_t kMinStackPages = 1U;
inline constexpr uint16_t kMaxStackPages = 12U;

struct [[gnu::packed]] Header {
    uint8_t magic[8];
    uint16_t version;
    uint16_t header_size;
    uint16_t machine;
    uint16_t flags;
    uint32_t abi_version;
    uint32_t image_size;
    uint32_t entry_offset;
    uint32_t text_offset;
    uint32_t text_size;
    uint32_t rodata_offset;
    uint32_t rodata_size;
    uint32_t data_offset;
    uint32_t data_size;
    uint32_t bss_size;
    uint16_t stack_pages;
    uint8_t reserved[6];
};
static_assert(sizeof(Header) == 64U);

inline constexpr uint8_t kMagic[8] = {'S','O','S','O','S',0U,0U,0U};

constexpr bool range_valid(uint32_t offset, uint32_t length,
                           uint32_t image_size) noexcept {
    if (length == 0U) return offset == 0U;
    return offset >= sizeof(Header) && offset <= image_size &&
           length <= image_size - offset;
}
constexpr bool ranges_overlap(uint32_t a_offset, uint32_t a_size,
                              uint32_t b_offset, uint32_t b_size) noexcept {
    if (a_size == 0U || b_size == 0U) return false;
    const uint64_t a_end = static_cast<uint64_t>(a_offset) + a_size;
    const uint64_t b_end = static_cast<uint64_t>(b_offset) + b_size;
    return static_cast<uint64_t>(a_offset) < b_end &&
           static_cast<uint64_t>(b_offset) < a_end;
}

inline bool validate(const uint8_t* image, uint64_t image_size,
                     Header* output) noexcept {
    if (image == nullptr || output == nullptr ||
        image_size < sizeof(Header) || image_size > kMaxImageBytes) return false;
    Header header{};
    auto* destination = reinterpret_cast<uint8_t*>(&header);
    for (uint32_t i = 0U; i < sizeof(Header); ++i) destination[i] = image[i];
    for (uint32_t i = 0U; i < sizeof(kMagic); ++i)
        if (header.magic[i] != kMagic[i]) return false;
    if (header.version != kVersion || header.header_size != sizeof(Header) ||
        header.machine != kMachineX86_64 || header.flags != 0U ||
        header.abi_version != kAbiVersion ||
        header.image_size != image_size ||
        header.text_size == 0U || header.text_size > kMaxTextBytes ||
        header.entry_offset >= header.text_size ||
        header.rodata_size > kMaxRodataBytes ||
        header.data_size > kMaxDataAndBssBytes ||
        header.bss_size > kMaxDataAndBssBytes - header.data_size ||
        header.stack_pages < kMinStackPages ||
        header.stack_pages > kMaxStackPages) return false;
    for (uint8_t value : header.reserved) if (value != 0U) return false;
    if (!range_valid(header.text_offset, header.text_size, header.image_size) ||
        !range_valid(header.rodata_offset, header.rodata_size, header.image_size) ||
        !range_valid(header.data_offset, header.data_size, header.image_size)) return false;
    if (ranges_overlap(header.text_offset, header.text_size,
                       header.rodata_offset, header.rodata_size) ||
        ranges_overlap(header.text_offset, header.text_size,
                       header.data_offset, header.data_size) ||
        ranges_overlap(header.rodata_offset, header.rodata_size,
                       header.data_offset, header.data_size)) return false;
    *output = header;
    return true;
}
}
#endif

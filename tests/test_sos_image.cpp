#include "sosos/sos_image.hpp"
#include <cstdlib>
#include <cstring>
#include <iostream>

int main() {
    using namespace sosos::sos_image;
    uint8_t image[kMaxImageBytes]{};
    Header header{};
    std::memcpy(header.magic, kMagic, sizeof(kMagic));
    header.version = kVersion;
    header.header_size = static_cast<uint16_t>(sizeof(Header));
    header.machine = kMachineX86_64;
    header.abi_version = kAbiVersion;
    header.image_size = static_cast<uint32_t>(sizeof(image));
    header.entry_offset = 0U;
    header.text_offset = static_cast<uint32_t>(sizeof(Header));
    header.text_size = 16U;
    header.rodata_offset = 80U;
    header.rodata_size = kMaxRodataBytes;
    header.data_offset = 80U + kMaxRodataBytes;
    header.data_size = 8U;
    header.bss_size = 16U;
    header.stack_pages = 2U;
    std::memcpy(image, &header, sizeof(header));
    Header parsed{};
    if (!validate(image, sizeof(image), &parsed) ||
        parsed.text_offset != sizeof(Header) || parsed.text_size != 16U) {
        return EXIT_FAILURE;
    }
    auto expect_invalid = [&](const Header& candidate) {
        std::memcpy(image, &candidate, sizeof(candidate));
        return !validate(image, sizeof(image), &parsed);
    };
    Header maximum_text = header;
    maximum_text.text_size = kMaxTextBytes;
    maximum_text.rodata_offset = 0U;
    maximum_text.rodata_size = 0U;
    maximum_text.data_offset = 0U;
    maximum_text.data_size = 0U;
    maximum_text.bss_size = 0U;
    std::memcpy(image, &maximum_text, sizeof(maximum_text));
    if (!validate(image, sizeof(image), &parsed) ||
        parsed.text_size != kMaxTextBytes) return EXIT_FAILURE;
    maximum_text.text_size = kMaxTextBytes + 1U;
    if (!expect_invalid(maximum_text)) return EXIT_FAILURE;
    Header bad = header;
    bad.magic[0] = 'X';
    if (!expect_invalid(bad)) return EXIT_FAILURE;
    bad = header; bad.machine = 0x0003U;
    if (!expect_invalid(bad)) return EXIT_FAILURE;
    bad = header; bad.entry_offset = bad.text_size;
    if (!expect_invalid(bad)) return EXIT_FAILURE;
    bad = header; bad.text_offset = UINT32_MAX - 4U; bad.text_size = 32U;
    if (!expect_invalid(bad)) return EXIT_FAILURE;
    bad = header; bad.rodata_offset = bad.text_offset + 8U; bad.rodata_size = 8U;
    if (!expect_invalid(bad)) return EXIT_FAILURE;
    bad = header; bad.rodata_size = kMaxRodataBytes + 1U;
    bad.data_offset = 80U + kMaxRodataBytes + 1U;
    if (!expect_invalid(bad)) return EXIT_FAILURE;
    bad = header; bad.stack_pages = 0U;
    if (!expect_invalid(bad)) return EXIT_FAILURE;
    bad = header; bad.flags = 1U;
    if (!expect_invalid(bad)) return EXIT_FAILURE;
    bad = header; bad.abi_version = kAbiVersion + 1U;
    if (!expect_invalid(bad)) return EXIT_FAILURE;
    bad = header; bad.image_size = 1U;
    if (!expect_invalid(bad)) return EXIT_FAILURE;
    bad = header; bad.bss_size = kMaxDataAndBssBytes + 1U;
    if (!expect_invalid(bad)) return EXIT_FAILURE;
    if (validate(image, sizeof(image) - 1U, &parsed) ||
        validate(nullptr, sizeof(image), &parsed) ||
        validate(image, sizeof(image), nullptr)) return EXIT_FAILURE;
    std::cout << "PASS: SOS native image header, bounds, overlap, ABI, and stack validation\n";
    return EXIT_SUCCESS;
}

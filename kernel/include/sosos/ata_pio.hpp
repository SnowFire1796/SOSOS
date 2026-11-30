#ifndef SOSOS_X86_64_ATA_PIO_HPP
#define SOSOS_X86_64_ATA_PIO_HPP
#include <stdint.h>
#include "sosos/block_device.hpp"
namespace sosos::storage::ata {
struct Device { bool present;uint8_t drive;uint64_t sectors; };
bool identify(uint8_t drive,Device* out) noexcept;
bool read_sectors(void* context,uint64_t lba,uint32_t count,void* output) noexcept;
bool write_sectors(void* context,uint64_t lba,uint32_t count,const void* input) noexcept;
BlockDevice as_block_device(Device& device) noexcept;
}
#endif

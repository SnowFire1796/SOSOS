#ifndef SOSOS_STORAGE_SERVICE_HPP
#define SOSOS_STORAGE_SERVICE_HPP
#include <stdint.h>
namespace sosos::storage::service {
struct Info { uint64_t sector_count;uint32_t sector_size; };
bool initialize() noexcept;
bool ready() noexcept;
bool info(Info* output) noexcept;
bool read_blocks(uint64_t lba,uint32_t count,void* output) noexcept;
bool write_blocks(uint64_t lba,uint32_t count,const void* input) noexcept;
bool flush() noexcept;
bool read_boot_file(const char* path,void* output,uint32_t capacity,uint32_t* bytes_read) noexcept;
}
#endif

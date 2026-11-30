#ifndef SOSOS_STORAGE_SERVICE_HPP
#define SOSOS_STORAGE_SERVICE_HPP
#include <stdint.h>
#include "sosos/fat32.hpp"
namespace sosos::storage::service {
struct Info { uint32_t type;uint32_t size;uint32_t attributes; };
bool initialize() noexcept;
bool ready() noexcept;
bool stat(const char* path,Info* output) noexcept;
bool read(const char* path,uint32_t offset,void* output,uint32_t capacity,uint32_t* bytes_read) noexcept;
bool write(const char* path,uint32_t offset,const void* input,uint32_t length) noexcept;
bool create(const char* path,uint32_t type) noexcept;
bool remove(const char* path) noexcept;
bool list(const char* path,uint32_t index,fat32::Volume::DirectoryEntry* output) noexcept;
bool read_whole(const char* path,void* output,uint32_t capacity,uint32_t* bytes_read) noexcept;
}
#endif

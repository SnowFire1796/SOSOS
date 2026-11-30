#ifndef SOSOS_BLOCK_DEVICE_HPP
#define SOSOS_BLOCK_DEVICE_HPP
#include <stdint.h>
namespace sosos::storage {
inline constexpr uint32_t kSectorBytes=512U;
using ReadSectors=bool(*)(void*,uint64_t,uint32_t,void*) noexcept;
using WriteSectors=bool(*)(void*,uint64_t,uint32_t,const void*) noexcept;
using FlushDevice=bool(*)(void*) noexcept;
struct BlockDevice {
 void* context;
 uint64_t sector_count;
 uint32_t sector_size;
 ReadSectors read;
 WriteSectors write;
 FlushDevice flush=nullptr;
};
constexpr bool valid(const BlockDevice& d) noexcept {
 return d.context!=nullptr&&d.sector_count!=0U&&d.sector_size==kSectorBytes&&d.read!=nullptr;
}
constexpr bool range_valid(const BlockDevice& d,uint64_t lba,uint32_t count) noexcept {
 return valid(d)&&count!=0U&&lba<d.sector_count&&
        static_cast<uint64_t>(count)<=d.sector_count-lba;
}
inline bool read(const BlockDevice& d,uint64_t lba,uint32_t count,void* out) noexcept {
 return out!=nullptr&&range_valid(d,lba,count)&&d.read(d.context,lba,count,out);
}
inline bool write(const BlockDevice& d,uint64_t lba,uint32_t count,const void* in) noexcept {
 return in!=nullptr&&d.write!=nullptr&&range_valid(d,lba,count)&&d.write(d.context,lba,count,in);
}
inline bool flush(const BlockDevice& d) noexcept { return valid(d)&&(d.flush==nullptr||d.flush(d.context)); }
}
#endif

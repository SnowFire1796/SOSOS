#include "sosos/storage_service.hpp"
#include "sosos/ata_pio.hpp"
#include "sosos/fat32.hpp"
namespace sosos::storage::service {
namespace {
ata::Device disk{};
BlockDevice device{};
fat32::Volume boot_volume;
bool mounted=false;
}
bool initialize() noexcept {
 mounted=false;
 if(!ata::identify(1U,&disk))return false;
 device=ata::as_block_device(disk);
 mounted=boot_volume.mount(device,0U);
 return mounted;
}
bool ready() noexcept { return mounted; }
bool info(Info* output) noexcept {
 if(!mounted||output==nullptr)return false;
 output->sector_count=device.sector_count;output->sector_size=device.sector_size;return true;
}
bool read_blocks(uint64_t lba,uint32_t count,void* output) noexcept {
 return mounted&&storage::read(device,lba,count,output);
}
bool write_blocks(uint64_t lba,uint32_t count,const void* input) noexcept {
 return mounted&&storage::write(device,lba,count,input);
}
bool flush() noexcept { return mounted&&storage::flush(device); }
bool read_boot_file(const char* path,void* output,uint32_t capacity,uint32_t* bytes_read) noexcept {
 return mounted&&boot_volume.read_file(path,output,capacity,bytes_read);
}
}

#include "sosos/storage_service.hpp"
#include "sosos/ata_pio.hpp"
namespace sosos::storage::service {
namespace {
ata::Device disk{};
fat32::Volume volume;
bool mounted=false;
}
bool initialize() noexcept {
 mounted=false;
 if(!ata::identify(1U,&disk))return false;
 const BlockDevice block=ata::as_block_device(disk);
 mounted=volume.mount(block,0U);
 return mounted;
}
bool ready() noexcept { return mounted; }
bool stat(const char* path,Info* output) noexcept {
 if(!mounted||output==nullptr)return false;
 fat32::Volume::DirectoryEntry entry{};
 if(!volume.stat_path(path,&entry))return false;
 output->type=(entry.attributes&0x10U)!=0U?1U:2U;
 output->size=entry.size;output->attributes=entry.attributes;return true;
}
bool read(const char* path,uint32_t offset,void* output,uint32_t capacity,uint32_t* bytes_read) noexcept {
 return mounted&&volume.read_file_range(path,offset,output,capacity,bytes_read);
}
bool write(const char* path,uint32_t offset,const void* input,uint32_t length) noexcept {
 return mounted&&volume.write_file_at(path,offset,input,length);
}
bool create(const char* path,uint32_t type) noexcept {
 if(!mounted)return false;
 return type==1U?volume.create_directory(path):(type==2U&&volume.create_file(path));
}
bool remove(const char* path) noexcept {
 if(!mounted)return false;
 return volume.remove_file(path)||volume.remove_directory(path);
}
bool list(const char* path,uint32_t index,fat32::Volume::DirectoryEntry* output) noexcept {
 return mounted&&volume.list_directory(path,index,output);
}
bool read_whole(const char* path,void* output,uint32_t capacity,uint32_t* bytes_read) noexcept {
 return mounted&&volume.read_file(path,output,capacity,bytes_read);
}
}

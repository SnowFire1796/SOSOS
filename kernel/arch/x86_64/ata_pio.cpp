#include "sosos/ata_pio.hpp"
#include "sosos/kernel.hpp"
#include "sosos/ata_flush_policy.hpp"
namespace sosos::storage::ata {
namespace {
constexpr uint16_t kData=0x1F0U,kCount=0x1F2U,kLba0=0x1F3U,kLba1=0x1F4U,kLba2=0x1F5U,kDrive=0x1F6U,kStatus=0x1F7U,kCommand=0x1F7U;
constexpr uint8_t kBusy=0x80U,kFault=0x20U,kErrorBit=0x01U,kDrq=0x08U;
uint8_t in8(uint16_t port) noexcept {uint8_t v;__asm__ volatile("inb %1,%0":"=a"(v):"Nd"(port));return v;}
void out8(uint16_t port,uint8_t v) noexcept {__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(port));}
void insw(uint16_t port,void* buffer,uint32_t words) noexcept {__asm__ volatile("cld; rep insw":"+D"(buffer),"+c"(words):"d"(port):"memory");}
void outsw(uint16_t port,const void* buffer,uint32_t words) noexcept {__asm__ volatile("cld; rep outsw":"+S"(buffer),"+c"(words):"d"(port):"memory");}
void delay400ns() noexcept {for(uint32_t i=0;i<4U;++i)(void)in8(0x3F6U);}
bool wait_status(bool require_drq,uint32_t timeout=1000000U) noexcept {for(uint32_t i=0;i<timeout;++i){const uint8_t s=in8(kStatus);if(s==0U||s==0xFFU)return false;if((s&kBusy)==0U){if((s&(kFault|kErrorBit))!=0U)return false;if(!require_drq||(s&kDrq)!=0U)return true;}}return false;}
bool valid_request(const Device& d,uint64_t lba,uint32_t count) noexcept {return d.present&&count>0U&&count<=255U&&lba<d.sectors&&count<=d.sectors-lba&&lba+count<=0x10000000ULL;}
void select(const Device& d,uint64_t lba) noexcept {out8(kDrive,static_cast<uint8_t>(0xE0U|(static_cast<uint32_t>(d.drive)<<4U)|((lba>>24U)&0x0FU)));delay400ns();}
}
bool identify(uint8_t drive,Device* out) noexcept {
 if(out==nullptr||drive>1U)return false;out->present=false;out->flush_supported=false;out->flush_ext_supported=false;out->write_cache_disabled=false;out->drive=drive;out->sectors=0U;
 out8(kDrive,static_cast<uint8_t>(0xA0U|(static_cast<uint32_t>(drive)<<4U)));delay400ns();out8(kCount,0U);out8(kLba0,0U);out8(kLba1,0U);out8(kLba2,0U);out8(kCommand,0xECU);
 if(in8(kStatus)==0U||!wait_status(true))return false;
 const uint8_t mid=in8(kLba1),high=in8(kLba2);if(mid!=0U||high!=0U)return false;
 uint16_t identify_data[256U];insw(kData,identify_data,256U);
 const uint32_t sectors=static_cast<uint32_t>(identify_data[60U])|(static_cast<uint32_t>(identify_data[61U])<<16U);
 if(sectors==0U)return false;out->present=true;out->sectors=sectors;const FlushPolicy policy=decode_flush_policy(identify_data[82U],identify_data[83U],identify_data[85U],identify_data[87U]);out->flush_supported=policy.flush_cache;out->flush_ext_supported=policy.flush_cache_ext;out->write_cache_disabled=policy.write_cache_disabled;serial_write("SOSOS: ATA: IDENTIFY word82=");serial_write_hex(identify_data[82U]);serial_write(" word83=");serial_write_hex(identify_data[83U]);serial_write(out->flush_supported?" FLUSH CACHE":" no FLUSH CACHE");serial_write(out->flush_ext_supported?" FLUSH CACHE EXT":" no FLUSH CACHE EXT");serial_write(policy.write_cache_disabled?" write cache disabled\n":" write cache not confirmed disabled\n");return true;
}
bool read_sectors(void* context,uint64_t lba,uint32_t count,void* output) noexcept {
 if(context==nullptr||output==nullptr)return false;auto& d=*static_cast<Device*>(context);if(!valid_request(d,lba,count))return false;
 auto* bytes=static_cast<uint8_t*>(output);
 for(uint32_t i=0;i<count;++i){const uint64_t sector=lba+i;select(d,sector);out8(kCount,1U);out8(kLba0,static_cast<uint8_t>(sector));out8(kLba1,static_cast<uint8_t>(sector>>8U));out8(kLba2,static_cast<uint8_t>(sector>>16U));out8(kCommand,0x20U);if(!wait_status(true))return false;insw(kData,bytes+i*512U,256U);delay400ns();}
 return true;
}
bool write_sectors(void* context,uint64_t lba,uint32_t count,const void* input) noexcept {
 if(context==nullptr||input==nullptr)return false;auto& d=*static_cast<Device*>(context);if(!valid_request(d,lba,count))return false;
 const auto* bytes=static_cast<const uint8_t*>(input);
 for(uint32_t i=0;i<count;++i){const uint64_t sector=lba+i;select(d,sector);out8(kCount,1U);out8(kLba0,static_cast<uint8_t>(sector));out8(kLba1,static_cast<uint8_t>(sector>>8U));out8(kLba2,static_cast<uint8_t>(sector>>16U));out8(kCommand,0x30U);if(!wait_status(true))return false;outsw(kData,bytes+i*512U,256U);delay400ns();if(!wait_status(false))return false;}
 return true;
}
bool flush_cache(void* context) noexcept {
 if(context==nullptr)return false;auto& d=*static_cast<Device*>(context);
 if(!d.present)return false;
 if(!d.flush_supported&&!d.flush_ext_supported)return d.write_cache_disabled;
 select(d,0U);out8(kCommand,d.flush_ext_supported?0xEAU:0xE7U);const bool ok=wait_status(false,100000000U);if(!ok){serial_write("SOSOS: ATA: FLUSH CACHE failed status=");serial_write_hex(in8(kStatus));serial_write("\n");}return ok;
}
BlockDevice as_block_device(Device& d) noexcept {return {&d,d.sectors,kSectorBytes,read_sectors,write_sectors,flush_cache};}
}

#ifndef SOSOS_FAT32_HPP
#define SOSOS_FAT32_HPP
#include <stdint.h>
#include "sosos/block_device.hpp"
namespace sosos::storage::fat32 {
inline constexpr uint32_t kFat32MinClusters=65525U;
struct Geometry { uint64_t partition_lba;uint32_t sectors_per_cluster;uint32_t reserved_sectors;uint32_t fat_count;uint32_t sectors_per_fat;uint32_t total_sectors;uint32_t root_cluster;uint32_t first_data_sector;uint32_t cluster_count; };
constexpr uint32_t le16(const uint8_t* p) noexcept { return static_cast<uint32_t>(p[0])|(static_cast<uint32_t>(p[1])<<8U); }
constexpr uint32_t le32(const uint8_t* p) noexcept { return le16(p)|(le16(p+2U)<<16U); }
inline bool parse_bpb(const uint8_t* b,uint64_t partition_lba,uint64_t device_sectors,Geometry* out) noexcept {
 if(b==nullptr||out==nullptr||b[510]!=0x55U||b[511]!=0xAAU)return false;
 const uint32_t bytes=le16(b+11U),spc=b[13],reserved=le16(b+14U),fats=b[16],root_entries=le16(b+17U),total16=le16(b+19U),fat16=le16(b+22U),total32=le32(b+32U),fat32=le32(b+36U),root=le32(b+44U);
 const uint32_t total=total16!=0U?total16:total32;
 if(bytes!=kSectorBytes||spc==0U||(spc&(spc-1U))!=0U||spc>128U||reserved==0U||fats==0U||fats>2U||root_entries!=0U||fat16!=0U||fat32==0U||total==0U)return false;
 const uint64_t fats_span=static_cast<uint64_t>(fats)*fat32;
 const uint64_t first=static_cast<uint64_t>(reserved)+fats_span;
 if(first>=total||partition_lba>device_sectors||total>device_sectors-partition_lba)return false;
 const uint32_t clusters=static_cast<uint32_t>((total-first)/spc);
 if(clusters<kFat32MinClusters||root<2U||root>=clusters+2U)return false;
 if(fat32<((clusters+2U)*4ULL+kSectorBytes-1U)/kSectorBytes)return false;
 out->partition_lba=partition_lba;out->sectors_per_cluster=spc;out->reserved_sectors=reserved;out->fat_count=fats;out->sectors_per_fat=fat32;out->total_sectors=total;out->root_cluster=root;out->first_data_sector=static_cast<uint32_t>(first);out->cluster_count=clusters;return true;
}
inline bool cluster_lba(const Geometry& g,uint32_t cluster,uint32_t* lba) noexcept {
 if(lba==nullptr||cluster<2U||cluster>=g.cluster_count+2U)return false;
 const uint64_t relative=static_cast<uint64_t>(g.first_data_sector)+static_cast<uint64_t>(cluster-2U)*g.sectors_per_cluster;
 if(relative>=g.total_sectors||g.sectors_per_cluster>g.total_sectors-relative)return false;
 *lba=static_cast<uint32_t>(relative);return true;
}
inline bool fat_entry_location(const Geometry& g,uint32_t cluster,uint32_t* sector,uint32_t* offset) noexcept {
 if(sector==nullptr||offset==nullptr||cluster>=g.cluster_count+2U)return false;
 const uint64_t byte_offset=static_cast<uint64_t>(cluster)*4U;
 const uint64_t sector_index=byte_offset/kSectorBytes;
 if(sector_index>=g.sectors_per_fat)return false;
 *sector= g.reserved_sectors+static_cast<uint32_t>(sector_index);*offset=static_cast<uint32_t>(byte_offset%kSectorBytes);return true;
}
inline uint32_t next_cluster(const uint8_t* fat_sector,uint32_t offset) noexcept { return le32(fat_sector+offset)&0x0FFFFFFFU; }
inline bool valid_next_cluster(const Geometry& g,uint32_t cluster) noexcept {
 return (cluster>=2U&&cluster<g.cluster_count+2U)||cluster>=0x0FFFFFF8U;
}
inline bool read_sector(const BlockDevice& d,const Geometry& g,uint32_t relative,void* out) noexcept {
 return relative<g.total_sectors&&read(d,g.partition_lba+relative,1U,out);
}
inline bool read_cluster(const BlockDevice& d,const Geometry& g,uint32_t cluster,void* out) noexcept {
 uint32_t lba=0U;if(out==nullptr||!cluster_lba(g,cluster,&lba))return false;
 return read(d,g.partition_lba+lba,g.sectors_per_cluster,out);
}
class Volume {
public:
 bool mount(const BlockDevice& device,uint64_t partition_lba) noexcept {
  uint8_t boot[kSectorBytes];if(!read(device,partition_lba,1U,boot))return false;
  Geometry parsed{};if(!parse_bpb(boot,partition_lba,device.sector_count,&parsed))return false;
  device_=device;geometry_=parsed;mounted_=true;return true;
 }
 bool mounted() const noexcept { return mounted_; }
 const Geometry& geometry() const noexcept { return geometry_; }
 bool read_root_file(const char short_name[11],void* output,uint32_t capacity,uint32_t* bytes_read) const noexcept {
  if(!mounted_||short_name==nullptr||bytes_read==nullptr)return false;
  uint32_t first=0U,size=0U;if(!find_root_file(short_name,&first,&size)||size>capacity||(size!=0U&&output==nullptr))return false;
  *bytes_read=0U;if(size==0U)return true;
  auto* dst=static_cast<uint8_t*>(output);uint32_t cluster=first,remaining=size;
  for(uint32_t visited=0U;visited<geometry_.cluster_count&&remaining!=0U;++visited){
   uint32_t lba=0U;if(!cluster_lba(geometry_,cluster,&lba))return false;
   for(uint32_t s=0U;s<geometry_.sectors_per_cluster&&remaining!=0U;++s){
    uint8_t sector[kSectorBytes];if(!read_sector(device_,geometry_,lba+s,sector))return false;
    const uint32_t amount=remaining<kSectorBytes?remaining:kSectorBytes;
    for(uint32_t i=0U;i<amount;++i)dst[*bytes_read+i]=sector[i];
    *bytes_read+=amount;remaining-=amount;
   }
   if(remaining==0U)return true;
   if(!next(cluster,&cluster))return false;
  }
  return false;
 }
private:
 BlockDevice device_{};Geometry geometry_{};bool mounted_=false;
 bool next(uint32_t cluster,uint32_t* result) const noexcept {
  uint32_t sector=0U,offset=0U;if(result==nullptr||!fat_entry_location(geometry_,cluster,&sector,&offset))return false;
  uint8_t data[kSectorBytes];if(!read_sector(device_,geometry_,sector,data))return false;
  const uint32_t value=next_cluster(data,offset);if(!valid_next_cluster(geometry_,value)||value>=0x0FFFFFF8U)return false;
  *result=value;return true;
 }
 bool find_root_file(const char name[11],uint32_t* first,uint32_t* size) const noexcept {
  if(first==nullptr||size==nullptr)return false;
  uint32_t cluster=geometry_.root_cluster;
  for(uint32_t visited=0U;visited<geometry_.cluster_count;++visited){
   uint32_t lba=0U;if(!cluster_lba(geometry_,cluster,&lba))return false;
   for(uint32_t s=0U;s<geometry_.sectors_per_cluster;++s){
    uint8_t sector[kSectorBytes];if(!read_sector(device_,geometry_,lba+s,sector))return false;
    for(uint32_t off=0U;off<kSectorBytes;off+=32U){
     const uint8_t* entry=sector+off;if(entry[0]==0U)return false;
     if(entry[0]==0xE5U||entry[11]==0x0FU||(entry[11]&0x08U)!=0U)continue;
     bool match=true;for(uint32_t i=0U;i<11U;++i)if(entry[i]!=static_cast<uint8_t>(name[i]))match=false;
     if(!match)continue;if((entry[11]&0x10U)!=0U)return false;
     *first=(static_cast<uint32_t>(le16(entry+20U))<<16U)|le16(entry+26U);
     *size=le32(entry+28U);return *size==0U||(*first>=2U&&*first<geometry_.cluster_count+2U);
    }
   }
   if(!next(cluster,&cluster))return false;
  }
  return false;
 }
};
}
#endif

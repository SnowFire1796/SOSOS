#ifndef SOSOS_FAT32_HPP
#define SOSOS_FAT32_HPP
#include <stdint.h>
#include "sosos/block_device.hpp"
namespace sosos::storage::fat32 {
inline constexpr uint32_t kFat32MinClusters=65525U;
// Keep every data-cluster number below FAT32's reserved marker range.
inline constexpr uint32_t kFat32MaxClusterCount=0x0FFFFFEEU;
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
 if(clusters<kFat32MinClusters||clusters>kFat32MaxClusterCount||root<2U||root>=clusters+2U)return false;
 if(fat32<((clusters+2U)*4ULL+kSectorBytes-1U)/kSectorBytes)return false;
 out->partition_lba=partition_lba;out->sectors_per_cluster=spc;out->reserved_sectors=reserved;out->fat_count=fats;out->sectors_per_fat=fat32;out->total_sectors=total;out->root_cluster=root;out->first_data_sector=static_cast<uint32_t>(first);out->cluster_count=clusters;return true;
}
inline bool cluster_lba(const Geometry& g,uint32_t cluster,uint32_t* lba) noexcept {
 if(lba==nullptr||g.cluster_count<kFat32MinClusters||g.cluster_count>kFat32MaxClusterCount||cluster<2U||cluster>=g.cluster_count+2U)return false;
 const uint64_t relative=static_cast<uint64_t>(g.first_data_sector)+static_cast<uint64_t>(cluster-2U)*g.sectors_per_cluster;
 if(relative>=g.total_sectors||g.sectors_per_cluster>g.total_sectors-relative)return false;
 *lba=static_cast<uint32_t>(relative);return true;
}
inline bool fat_entry_location(const Geometry& g,uint32_t cluster,uint32_t* sector,uint32_t* offset) noexcept {
 if(sector==nullptr||offset==nullptr||g.cluster_count<kFat32MinClusters||g.cluster_count>kFat32MaxClusterCount||cluster>=g.cluster_count+2U)return false;
 const uint64_t byte_offset=static_cast<uint64_t>(cluster)*4U;
 const uint64_t sector_index=byte_offset/kSectorBytes;
 if(sector_index>=g.sectors_per_fat)return false;
 *sector= g.reserved_sectors+static_cast<uint32_t>(sector_index);*offset=static_cast<uint32_t>(byte_offset%kSectorBytes);return true;
}
inline uint32_t next_cluster(const uint8_t* fat_sector,uint32_t offset) noexcept { return le32(fat_sector+offset)&0x0FFFFFFFU; }
inline bool valid_next_cluster(const Geometry& g,uint32_t cluster) noexcept {
 return g.cluster_count>=kFat32MinClusters&&g.cluster_count<=kFat32MaxClusterCount&&
        ((cluster>=2U&&cluster<g.cluster_count+2U)||cluster>=0x0FFFFFF8U);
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
 BlockDevice device_{};Geometry geometry_{};bool mounted_=false;uint32_t next_free_=2U;
 bool write_sector(uint32_t relative,const uint8_t* data) noexcept {
  return data!=nullptr&&relative<geometry_.total_sectors&&sosos::storage::write(device_,geometry_.partition_lba+relative,1U,data);
 }
 bool read_fat_entry(uint32_t cluster,uint32_t* value) const noexcept {
  uint32_t sector=0U,offset=0U;if(value==nullptr||!fat_entry_location(geometry_,cluster,&sector,&offset))return false;
  uint8_t data[kSectorBytes];if(!read_sector(device_,geometry_,sector,data))return false;*value=next_cluster(data,offset);return true;
 }
 bool set_fat_entry(uint32_t cluster,uint32_t value) noexcept {
  uint32_t sector=0U,offset=0U;if(!fat_entry_location(geometry_,cluster,&sector,&offset))return false;
  for(uint32_t copy=0U;copy<geometry_.fat_count;++copy){
   uint8_t data[kSectorBytes];const uint32_t target=sector+copy*geometry_.sectors_per_fat;
   if(!read_sector(device_,geometry_,target,data))return false;
   const uint32_t old=le32(data+offset);const uint32_t updated=(old&0xF0000000U)|(value&0x0FFFFFFFU);
   data[offset]=static_cast<uint8_t>(updated);data[offset+1U]=static_cast<uint8_t>(updated>>8U);data[offset+2U]=static_cast<uint8_t>(updated>>16U);data[offset+3U]=static_cast<uint8_t>(updated>>24U);
   if(!write_sector(target,data))return false;
  }
  return true;
 }
 uint32_t allocate_cluster() noexcept {
  for(uint32_t attempt=0U;attempt<geometry_.cluster_count;++attempt){
   if(next_free_<2U||next_free_>=geometry_.cluster_count+2U)next_free_=2U;
   const uint32_t candidate=next_free_++;uint32_t value=0U;
   if(!read_fat_entry(candidate,&value))return 0U;
   if(value==0U)return set_fat_entry(candidate,0x0FFFFFFFU)?candidate:0U;
  }
  return 0U;
 }
 bool free_chain(uint32_t first) noexcept {
  uint32_t cluster=first;
  for(uint32_t visited=0U;visited<geometry_.cluster_count;++visited){
   uint32_t following=0U;if(!read_fat_entry(cluster,&following)||!set_fat_entry(cluster,0U))return false;
   if(following>=0x0FFFFFF8U)return true;
   if(!valid_next_cluster(geometry_,following))return false;cluster=following;
  }
  return false;
 }
 bool next(uint32_t cluster,uint32_t* result) const noexcept {
  uint32_t sector=0U,offset=0U;if(result==nullptr||!fat_entry_location(geometry_,cluster,&sector,&offset))return false;
  uint8_t data[kSectorBytes];if(!read_sector(device_,geometry_,sector,data))return false;
  const uint32_t value=next_cluster(data,offset);if(!valid_next_cluster(geometry_,value)||value>=0x0FFFFFF8U)return false;
  *result=value;return true;
 }
public:
 struct DirectoryEntry { char short_name[11U];uint8_t attributes;uint32_t first_cluster;uint32_t size; };
 bool create_file(const char* path) noexcept { return create_entry(path,0x20U); }
 bool create_directory(const char* path) noexcept {
  uint32_t parent=0U;char name[11U];
  bool exists=false;
  if(!resolve_parent(path,&parent,name)||!entry_exists(parent,name,&exists)||exists)return false;
  const uint32_t cluster=allocate_cluster();if(cluster==0U)return false;
  uint32_t lba=0U;if(!cluster_lba(geometry_,cluster,&lba)){(void)set_fat_entry(cluster,0U);return false;}
  uint8_t zero[kSectorBytes]{};
  for(uint32_t s=0U;s<geometry_.sectors_per_cluster;++s)
   if(!write_sector(lba+s,zero)){(void)set_fat_entry(cluster,0U);return false;}
  uint8_t first[kSectorBytes]{};first[0]='.';first[11]=0x10U;
  first[20]=static_cast<uint8_t>(cluster>>16U);first[21]=static_cast<uint8_t>(cluster>>24U);
  first[26]=static_cast<uint8_t>(cluster);first[27]=static_cast<uint8_t>(cluster>>8U);
  first[32]='.';first[33]='.';first[43]=0x10U;
  first[52]=static_cast<uint8_t>(parent>>16U);first[53]=static_cast<uint8_t>(parent>>24U);
  first[58]=static_cast<uint8_t>(parent);first[59]=static_cast<uint8_t>(parent>>8U);
  if(!write_sector(lba,first)||!sosos::storage::flush(device_)||
     !insert_directory_entry(parent,name,0x10U,cluster,0U)){
   (void)set_fat_entry(cluster,0U);return false;
  }
  // Publish the parent entry only after the new directory cluster is durable.
  return sosos::storage::flush(device_);
 }
 bool remove_file(const char* path) noexcept { return remove_entry(path,false); }
 bool remove_directory(const char* path) noexcept { return remove_entry(path,true); }
 bool list_directory(const char* path,uint32_t index,DirectoryEntry* output) const noexcept {
  if(output==nullptr)return false;uint32_t directory=0U;
  if(!resolve_directory(path,&directory))return false;
  uint32_t cluster=directory,seen=0U;
  for(uint32_t visited=0U;visited<geometry_.cluster_count;++visited){
   uint32_t lba=0U;if(!cluster_lba(geometry_,cluster,&lba))return false;
   for(uint32_t s=0U;s<geometry_.sectors_per_cluster;++s){
    uint8_t sector[kSectorBytes];if(!read_sector(device_,geometry_,lba+s,sector))return false;
    for(uint32_t off=0U;off<kSectorBytes;off+=32U){
     const uint8_t* entry=sector+off;if(entry[0]==0U)return false;
     if(entry[0]==0xE5U||entry[11]==0x0FU||(entry[11]&0x08U)!=0U)continue;
     if(entry[0]=='.')continue;
     if(seen++!=index)continue;
     for(uint32_t i=0U;i<11U;++i)output->short_name[i]=static_cast<char>(entry[i]);
     output->attributes=entry[11];output->first_cluster=(static_cast<uint32_t>(le16(entry+20U))<<16U)|le16(entry+26U);
     output->size=le32(entry+28U);return true;
    }
   }
   if(!next(cluster,&cluster))return false;
  }
  return false;
 }
 bool read_file(const char* path,void* output,uint32_t capacity,uint32_t* bytes_read) const noexcept {
  uint32_t first=0U,size=0U;
  if(!find_path_entry(path,&first,&size,nullptr,nullptr,nullptr))return false;
  if(bytes_read==nullptr||size>capacity||(size!=0U&&output==nullptr))return false;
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
 bool stat_path(const char* path,DirectoryEntry* output) const noexcept {
  if(output==nullptr||path==nullptr)return false;
  if(path[0]=='/'&&path[1]=='\0'){
   for(uint32_t i=0U;i<11U;++i)output->short_name[i]=' ';
   output->attributes=0x10U;output->first_cluster=geometry_.root_cluster;output->size=0U;return mounted_;
  }
  uint32_t first=0U,size=0U;uint8_t attributes=0U;char name[11U];
  if(find_path_entry(path,&first,&size,nullptr,nullptr,name,&attributes)){
   for(uint32_t i=0U;i<11U;++i)output->short_name[i]=name[i];
   output->attributes=attributes;output->first_cluster=first;output->size=size;return true;
  }
  uint32_t directory=0U;if(!resolve_directory(path,&directory))return false;
  uint32_t parent=0U;char component[11U];
  if(!resolve_parent(path,&parent,component))return false;
  for(uint32_t i=0U;i<11U;++i)output->short_name[i]=component[i];
  output->attributes=0x10U;output->first_cluster=directory;output->size=0U;return true;
 }
 bool read_file_range(const char* path,uint32_t offset,void* output,uint32_t capacity,uint32_t* bytes_read) const noexcept {
  if(bytes_read==nullptr||(capacity!=0U&&output==nullptr))return false;
  uint32_t cluster=0U,size=0U;
  if(!find_path_entry(path,&cluster,&size,nullptr,nullptr,nullptr)||offset>size)return false;
  *bytes_read=0U;uint32_t remaining=size-offset;if(remaining>capacity)remaining=capacity;
  if(remaining==0U)return true;
  const uint32_t cluster_bytes=geometry_.sectors_per_cluster*kSectorBytes;
  uint32_t skip=offset/cluster_bytes,within=offset%cluster_bytes;
  uint32_t visited=0U;
  while(skip!=0U){
   if(visited>=geometry_.cluster_count||!next(cluster,&cluster))return false;
   ++visited;--skip;
  }
  auto* destination=static_cast<uint8_t*>(output);
  while(remaining!=0U&&visited<geometry_.cluster_count){
   ++visited;
   uint32_t lba=0U;if(!cluster_lba(geometry_,cluster,&lba))return false;
   uint32_t sector_index=within/kSectorBytes,sector_offset=within%kSectorBytes;
   while(sector_index<geometry_.sectors_per_cluster&&remaining!=0U){
    uint8_t sector[kSectorBytes];if(!read_sector(device_,geometry_,lba+sector_index,sector))return false;
    uint32_t amount=kSectorBytes-sector_offset;if(amount>remaining)amount=remaining;
    for(uint32_t i=0U;i<amount;++i)destination[*bytes_read+i]=sector[sector_offset+i];
    *bytes_read+=amount;remaining-=amount;++sector_index;sector_offset=0U;
   }
   if(remaining!=0U&&!next(cluster,&cluster))return false;
   within=0U;
  }
  return remaining==0U;
 }
 bool write_file_at(const char* path,uint32_t offset,const void* input,uint32_t length) noexcept {
  if(!mounted_||(length!=0U&&input==nullptr)||device_.write==nullptr||
     length>UINT32_MAX-offset)return false;
  uint32_t old_first=0U,old_size=0U,dir_sector=0U,dir_offset=0U;
  char short_name[11U];
  if(!find_path_entry(path,&old_first,&old_size,&dir_sector,&dir_offset,short_name))return false;
  // A zero-byte write is a no-op, even when its offset lies beyond EOF.
  if(length==0U)return true;
  const uint32_t write_end=offset+length;
  const uint32_t new_size=write_end>old_size?write_end:old_size;
  const uint64_t cluster_bytes=static_cast<uint64_t>(geometry_.sectors_per_cluster)*kSectorBytes;
  const uint64_t needed=(static_cast<uint64_t>(new_size)+cluster_bytes-1U)/cluster_bytes;
  if(needed>geometry_.cluster_count)return false;

  uint32_t new_first=0U,previous=0U;
  for(uint64_t i=0U;i<needed;++i){
   const uint32_t cluster=allocate_cluster();
   if(cluster==0U){if(new_first!=0U)(void)free_chain(new_first);return false;}
   if(new_first==0U)new_first=cluster;
   else if(!set_fat_entry(previous,cluster)){(void)free_chain(new_first);return false;}
   previous=cluster;
  }

  const auto* source=static_cast<const uint8_t*>(input);
  uint32_t current=new_first,file_offset=0U;
  for(uint64_t i=0U;i<needed;++i){
   uint32_t lba=0U;
   if(!cluster_lba(geometry_,current,&lba)){if(new_first!=0U)(void)free_chain(new_first);return false;}
   for(uint32_t sector_index=0U;sector_index<geometry_.sectors_per_cluster;++sector_index){
    if(file_offset>=new_size)break;
    uint8_t sector[kSectorBytes]{};
    const uint32_t amount=(new_size-file_offset)<kSectorBytes?(new_size-file_offset):kSectorBytes;
    if(file_offset<old_size){
     const uint32_t old_amount=(old_size-file_offset)<amount?(old_size-file_offset):amount;
     uint32_t copied=0U;
     if(!read_file_range(path,file_offset,sector,old_amount,&copied)||copied!=old_amount){
      if(new_first!=0U)(void)free_chain(new_first);return false;
     }
    }
    const uint32_t sector_end=file_offset+amount;
    const uint32_t patch_begin=file_offset>offset?file_offset:offset;
    const uint32_t patch_end=sector_end<write_end?sector_end:write_end;
    if(patch_begin<patch_end)
     for(uint32_t j=patch_begin;j<patch_end;++j)sector[j-file_offset]=source[j-offset];
    if(!write_sector(lba+sector_index,sector)){
     if(new_first!=0U)(void)free_chain(new_first);return false;
    }
    file_offset+=amount;
   }
   if(i+1U<needed){
    uint32_t following=0U;
    if(!read_fat_entry(current,&following)||!valid_next_cluster(geometry_,following)||
       following>=0x0FFFFFF8U){if(new_first!=0U)(void)free_chain(new_first);return false;}
    current=following;
   }
  }

  // Persist the replacement data and FAT chain before publishing its directory entry.
  if(!sosos::storage::flush(device_)){if(new_first!=0U)(void)free_chain(new_first);return false;}
  uint8_t directory[kSectorBytes];
  if(!read_sector(device_,geometry_,dir_sector,directory)){if(new_first!=0U)(void)free_chain(new_first);return false;}
  uint8_t* entry=directory+dir_offset;
  for(uint32_t i=0U;i<11U;++i)if(entry[i]!=static_cast<uint8_t>(short_name[i])){
   if(new_first!=0U)(void)free_chain(new_first);return false;
  }
  entry[20]=static_cast<uint8_t>(new_first>>16U);entry[21]=static_cast<uint8_t>(new_first>>24U);
  entry[26]=static_cast<uint8_t>(new_first);entry[27]=static_cast<uint8_t>(new_first>>8U);
  entry[28]=static_cast<uint8_t>(new_size);entry[29]=static_cast<uint8_t>(new_size>>8U);
  entry[30]=static_cast<uint8_t>(new_size>>16U);entry[31]=static_cast<uint8_t>(new_size>>24U);
  if(!write_sector(dir_sector,directory)) {if(new_first!=0U)(void)free_chain(new_first);return false;}
  if(!sosos::storage::flush(device_))return false;
  if(old_first>=2U&&!free_chain(old_first))return false;
  return sosos::storage::flush(device_);
 }
 bool write_file(const char* path,const void* input,uint32_t size) noexcept {
  if(!mounted_||(size!=0U&&input==nullptr)||device_.write==nullptr)return false;
  uint32_t old_first=0U,old_size=0U,dir_sector=0U,dir_offset=0U;
  char short_name[11U];
  if(!find_path_entry(path,&old_first,&old_size,&dir_sector,&dir_offset,short_name))return false;
  const uint64_t cluster_bytes=static_cast<uint64_t>(geometry_.sectors_per_cluster)*kSectorBytes;
  const uint64_t needed=(static_cast<uint64_t>(size)+cluster_bytes-1U)/cluster_bytes;
  if(needed>geometry_.cluster_count)return false;
  uint32_t new_first=0U,previous=0U;
  for(uint64_t i=0U;i<needed;++i){
   const uint32_t cluster=allocate_cluster();
   if(cluster==0U){if(new_first!=0U)(void)free_chain(new_first);return false;}
   if(new_first==0U)new_first=cluster;
   else if(!set_fat_entry(previous,cluster)){(void)free_chain(new_first);return false;}
   previous=cluster;
  }
  uint32_t remaining=size,current=new_first;const auto* source=static_cast<const uint8_t*>(input);
  for(uint64_t i=0U;i<needed;++i){
   uint32_t lba=0U;if(!cluster_lba(geometry_,current,&lba)){if(new_first!=0U)(void)free_chain(new_first);return false;}
   for(uint32_t s=0U;s<geometry_.sectors_per_cluster&&remaining!=0U;++s){
    uint8_t sector[kSectorBytes]{};const uint32_t amount=remaining<kSectorBytes?remaining:kSectorBytes;
    const uint32_t written=size-remaining;
    for(uint32_t j=0U;j<amount;++j)sector[j]=source[written+j];
    if(!write_sector(lba+s,sector)){(void)free_chain(new_first);return false;}
    remaining-=amount;
   }
   if(i+1U<needed){uint32_t following=0U;if(!read_fat_entry(current,&following)||!valid_next_cluster(geometry_,following)||following>=0x0FFFFFF8U){(void)free_chain(new_first);return false;}current=following;}
  }
  // The new cluster chain must be durable before the directory points to it.
  if(!sosos::storage::flush(device_)){if(new_first!=0U)(void)free_chain(new_first);return false;}
  uint8_t directory[kSectorBytes];if(!read_sector(device_,geometry_,dir_sector,directory)){if(new_first!=0U)(void)free_chain(new_first);return false;}
  uint8_t* entry=directory+dir_offset;
  for(uint32_t i=0U;i<11U;++i)if(entry[i]!=static_cast<uint8_t>(short_name[i])){if(new_first!=0U)(void)free_chain(new_first);return false;}
  entry[20]=static_cast<uint8_t>(new_first>>16U);entry[21]=static_cast<uint8_t>(new_first>>24U);
  entry[26]=static_cast<uint8_t>(new_first);entry[27]=static_cast<uint8_t>(new_first>>8U);
  entry[28]=static_cast<uint8_t>(size);entry[29]=static_cast<uint8_t>(size>>8U);entry[30]=static_cast<uint8_t>(size>>16U);entry[31]=static_cast<uint8_t>(size>>24U);
  if(!write_sector(dir_sector,directory)){if(new_first!=0U)(void)free_chain(new_first);return false;}
  // Commit the new directory entry before reclaiming the old cluster chain.
  // If power is lost between these flushes, the old chain may leak, but the
  // directory never points at clusters that have already been freed.
  if(!sosos::storage::flush(device_))return false;
  if(old_first>=2U&&!free_chain(old_first))return false;
  return sosos::storage::flush(device_);
 }
 bool write_root_file(const char short_name[11],const void* input,uint32_t size) noexcept {
  if(!mounted_||short_name==nullptr||(size!=0U&&input==nullptr)||device_.write==nullptr)return false;
  uint32_t old_first=0U,old_size=0U,dir_sector=0U,dir_offset=0U;
  if(!find_root_file(short_name,&old_first,&old_size,&dir_sector,&dir_offset))return false;
  const uint64_t cluster_bytes=static_cast<uint64_t>(geometry_.sectors_per_cluster)*kSectorBytes;
  const uint64_t needed=(static_cast<uint64_t>(size)+cluster_bytes-1U)/cluster_bytes;
  if(needed>geometry_.cluster_count)return false;
  uint32_t new_first=0U,previous=0U;
  for(uint64_t i=0U;i<needed;++i){
   const uint32_t cluster=allocate_cluster();
   if(cluster==0U){if(new_first!=0U)(void)free_chain(new_first);return false;}
   if(new_first==0U)new_first=cluster;
   else if(!set_fat_entry(previous,cluster)){(void)free_chain(new_first);return false;}
   previous=cluster;
  }
  uint32_t remaining=size;uint32_t current=new_first;const auto* source=static_cast<const uint8_t*>(input);
  for(uint64_t i=0U;i<needed;++i){
   uint32_t lba=0U;if(!cluster_lba(geometry_,current,&lba)){if(new_first!=0U)(void)free_chain(new_first);return false;}
   for(uint32_t s=0U;s<geometry_.sectors_per_cluster&&remaining!=0U;++s){
    uint8_t sector[kSectorBytes]{};const uint32_t amount=remaining<kSectorBytes?remaining:kSectorBytes;
    const uint32_t written=size-remaining;
    for(uint32_t j=0U;j<amount;++j)sector[j]=source[written+j];
    if(!write_sector(lba+s,sector)){(void)free_chain(new_first);return false;}
    remaining-=amount;
   }
   if(i+1U<needed){uint32_t following=0U;if(!read_fat_entry(current,&following)||!valid_next_cluster(geometry_,following)||following>=0x0FFFFFF8U){(void)free_chain(new_first);return false;}current=following;}
  }
  // The new cluster chain must be durable before the root entry is switched.
  if(!sosos::storage::flush(device_)){if(new_first!=0U)(void)free_chain(new_first);return false;}
  uint8_t directory[kSectorBytes];if(!read_sector(device_,geometry_,dir_sector,directory)){if(new_first!=0U)(void)free_chain(new_first);return false;}
  uint8_t* entry=directory+dir_offset;
  for(uint32_t i=0U;i<11U;++i)if(entry[i]!=static_cast<uint8_t>(short_name[i])){if(new_first!=0U)(void)free_chain(new_first);return false;}
  entry[20]=static_cast<uint8_t>(new_first>>16U);entry[21]=static_cast<uint8_t>(new_first>>24U);
  entry[26]=static_cast<uint8_t>(new_first);entry[27]=static_cast<uint8_t>(new_first>>8U);
  entry[28]=static_cast<uint8_t>(size);entry[29]=static_cast<uint8_t>(size>>8U);entry[30]=static_cast<uint8_t>(size>>16U);entry[31]=static_cast<uint8_t>(size>>24U);
  if(!write_sector(dir_sector,directory)){if(new_first!=0U)(void)free_chain(new_first);return false;}
  // Preserve the old chain until the replacement directory entry is durable.
  if(!sosos::storage::flush(device_))return false;
  if(old_first>=2U&&!free_chain(old_first))return false;
  return sosos::storage::flush(device_);
 }
private:
 bool resolve_directory(const char* path,uint32_t* output) const noexcept {
  if(!mounted_||path==nullptr||path[0]!='/'||output==nullptr)return false;
  uint32_t length=0U;while(length<256U&&path[length]!='\0')++length;
  if(length==256U)return false;
  uint32_t pos=1U,directory=geometry_.root_cluster;
  while(pos<length){
   while(pos<length&&path[pos]=='/')++pos;if(pos==length)break;
   const uint32_t begin=pos;while(pos<length&&path[pos]!='/')++pos;
   char name[11U];if(!short_name(path+begin,pos-begin,name))return false;
   uint32_t found=0U,size=0U;uint8_t attributes=0U;
   if(!find_entry_in_directory(directory,name,&found,&size,nullptr,nullptr,&attributes)||(attributes&0x10U)==0U)return false;
   directory=found;
  }
  *output=directory;return true;
 }
 bool resolve_parent(const char* path,uint32_t* parent,char name[11U]) const noexcept {
  if(!mounted_||path==nullptr||path[0]!='/'||parent==nullptr||name==nullptr)return false;
  uint32_t length=0U;while(length<256U&&path[length]!='\0')++length;
  if(length==0U||length>=256U||path[length-1U]=='/')return false;
  uint32_t split=length;while(split>0U&&path[split-1U]!='/')--split;
  if(!short_name(path+split,length-split,name))return false;
  if(split<=1U){*parent=geometry_.root_cluster;return true;}
  char parent_path[256U];for(uint32_t i=0U;i<split;++i)parent_path[i]=path[i];parent_path[split-1U]='\0';
  return resolve_directory(parent_path,parent);
 }
 bool entry_exists(uint32_t directory,const char name[11U],bool* exists) const noexcept {
  if(name==nullptr||exists==nullptr)return false;
  *exists=false;uint32_t cluster=directory;
  for(uint32_t visited=0U;visited<geometry_.cluster_count;++visited){
   uint32_t lba=0U;if(!cluster_lba(geometry_,cluster,&lba))return false;
   for(uint32_t sector_index=0U;sector_index<geometry_.sectors_per_cluster;++sector_index){
    uint8_t sector[kSectorBytes];if(!read_sector(device_,geometry_,lba+sector_index,sector))return false;
    for(uint32_t offset=0U;offset<kSectorBytes;offset+=32U){
     const uint8_t* entry=sector+offset;
     if(entry[0]==0U)return true;
     if(entry[0]==0xE5U||entry[11]==0x0FU||(entry[11]&0x08U)!=0U)continue;
     bool match=true;
     for(uint32_t i=0U;i<11U;++i)if(entry[i]!=static_cast<uint8_t>(name[i]))match=false;
     if(match){*exists=true;return true;}
    }
   }
   uint32_t following=0U;if(!read_fat_entry(cluster,&following))return false;
   if(following>=0x0FFFFFF8U)return true;
   if(!valid_next_cluster(geometry_,following))return false;
   cluster=following;
  }
  return false;
 }
 bool find_free_slot(uint32_t directory,uint32_t* sector_out,uint32_t* offset_out) const noexcept {
  if(sector_out==nullptr||offset_out==nullptr)return false;uint32_t cluster=directory;
  for(uint32_t visited=0U;visited<geometry_.cluster_count;++visited){
   uint32_t lba=0U;if(!cluster_lba(geometry_,cluster,&lba))return false;
   for(uint32_t s=0U;s<geometry_.sectors_per_cluster;++s){
    uint8_t data[kSectorBytes];if(!read_sector(device_,geometry_,lba+s,data))return false;
    for(uint32_t off=0U;off<kSectorBytes;off+=32U)
     if(data[off]==0U||data[off]==0xE5U){*sector_out=lba+s;*offset_out=off;return true;}
   }
   uint32_t following=0U;if(!read_fat_entry(cluster,&following))return false;
   if(following>=0x0FFFFFF8U)return false;
   if(!valid_next_cluster(geometry_,following))return false;cluster=following;
  }
  return false;
 }
 bool insert_directory_entry(uint32_t directory,const char name[11U],uint8_t attributes,uint32_t first,uint32_t size) noexcept {
  uint32_t sector=0U,offset=0U;if(!find_free_slot(directory,&sector,&offset))return false;
  uint8_t data[kSectorBytes];if(!read_sector(device_,geometry_,sector,data))return false;
  uint8_t* entry=data+offset;for(uint32_t i=0U;i<32U;++i)entry[i]=0U;
  for(uint32_t i=0U;i<11U;++i)entry[i]=static_cast<uint8_t>(name[i]);
  entry[11]=attributes;entry[20]=static_cast<uint8_t>(first>>16U);entry[21]=static_cast<uint8_t>(first>>24U);
  entry[26]=static_cast<uint8_t>(first);entry[27]=static_cast<uint8_t>(first>>8U);
  entry[28]=static_cast<uint8_t>(size);entry[29]=static_cast<uint8_t>(size>>8U);entry[30]=static_cast<uint8_t>(size>>16U);entry[31]=static_cast<uint8_t>(size>>24U);
  return write_sector(sector,data);
 }
 bool create_entry(const char* path,uint8_t attributes) noexcept {
  uint32_t parent=0U;char name[11U];bool exists=false;
  if(!resolve_parent(path,&parent,name)||!entry_exists(parent,name,&exists)||exists)return false;
  return insert_directory_entry(parent,name,attributes,0U,0U)&&sosos::storage::flush(device_);
 }
 bool directory_empty(const char* path,bool* empty) const noexcept {
  if(empty==nullptr)return false;
  uint32_t directory=0U;if(!resolve_directory(path,&directory))return false;
  uint32_t cluster=directory;
  for(uint32_t visited=0U;visited<geometry_.cluster_count;++visited){
   uint32_t lba=0U;if(!cluster_lba(geometry_,cluster,&lba))return false;
   for(uint32_t sector_index=0U;sector_index<geometry_.sectors_per_cluster;++sector_index){
    uint8_t sector[kSectorBytes];if(!read_sector(device_,geometry_,lba+sector_index,sector))return false;
    for(uint32_t off=0U;off<kSectorBytes;off+=32U){
     const uint8_t* entry=sector+off;
     if(entry[0]==0U){*empty=true;return true;}
     if(entry[0]==0xE5U||entry[11]==0x0FU||(entry[11]&0x08U)!=0U||entry[0]=='.')continue;
     *empty=false;return true;
    }
   }
   uint32_t following=0U;if(!read_fat_entry(cluster,&following))return false;
   if(following>=0x0FFFFFF8U){*empty=true;return true;}
   if(!valid_next_cluster(geometry_,following))return false;
   cluster=following;
  }
  return false;
 }
 bool remove_entry(const char* path,bool directory_required) noexcept {
  uint32_t first=0U,size=0U,sector=0U,offset=0U,parent=0U;char name[11U];uint8_t attributes=0U;
  if(!resolve_parent(path,&parent,name)||!find_entry_in_directory(parent,name,&first,&size,&sector,&offset,&attributes))return false;
  const bool is_directory=(attributes&0x10U)!=0U;if(is_directory!=directory_required)return false;
  if(is_directory){
   bool empty=false;if(!directory_empty(path,&empty)||!empty)return false;
  }
  uint8_t data[kSectorBytes];if(!read_sector(device_,geometry_,sector,data))return false;
  data[offset]=0xE5U;if(!write_sector(sector,data)||!sosos::storage::flush(device_))return false;
  if(first>=2U&&!free_chain(first))return false;
  return sosos::storage::flush(device_);
 }
 bool short_name(const char* component,uint32_t length,char output[11U]) const noexcept {
  if(component==nullptr||output==nullptr||length==0U)return false;
  for(uint32_t i=0U;i<11U;++i)output[i]=' ';
  uint32_t base=0U,extension=0U;bool dot=false;
  for(uint32_t i=0U;i<length;++i){
   char ch=component[i];
   if(ch=='.'){if(dot||base==0U){return false;}dot=true;continue;}
   if(ch<33||ch>126||ch=='/'||ch=='\\'||ch==' '||ch=='+'||ch==','||ch==';'||ch=='='||ch=='['||ch==']')return false;
   if(ch>='a'&&ch<='z')ch=static_cast<char>(ch-'a'+'A');
   if(!dot){if(base>=8U)return false;output[base++]=ch;}
   else {if(extension>=3U)return false;output[8U+extension++]=ch;}
  }
  return base!=0U;
 }
 bool find_entry_in_directory(uint32_t directory,const char name[11U],uint32_t* first,uint32_t* size,
                              uint32_t* entry_sector,uint32_t* entry_offset,uint8_t* attributes=nullptr) const noexcept {
  if(name==nullptr||first==nullptr||size==nullptr)return false;
  uint32_t cluster=directory;
  for(uint32_t visited=0U;visited<geometry_.cluster_count;++visited){
   uint32_t lba=0U;if(!cluster_lba(geometry_,cluster,&lba))return false;
   for(uint32_t s=0U;s<geometry_.sectors_per_cluster;++s){
    uint8_t sector[kSectorBytes];if(!read_sector(device_,geometry_,lba+s,sector))return false;
    for(uint32_t off=0U;off<kSectorBytes;off+=32U){
     const uint8_t* entry=sector+off;if(entry[0]==0U)return false;
     if(entry[0]==0xE5U||entry[11]==0x0FU||(entry[11]&0x08U)!=0U)continue;
     bool match=true;for(uint32_t i=0U;i<11U;++i)if(entry[i]!=static_cast<uint8_t>(name[i]))match=false;
     if(!match)continue;
     *first=(static_cast<uint32_t>(le16(entry+20U))<<16U)|le16(entry+26U);
     *size=le32(entry+28U);
     if(entry_sector!=nullptr)*entry_sector=lba+s;
     if(entry_offset!=nullptr)*entry_offset=off;
     if(attributes!=nullptr)*attributes=entry[11];
     return (entry[11]&0x10U)!=0U ? (*first>=2U&&*first<geometry_.cluster_count+2U) :
            (*size==0U||(*first>=2U&&*first<geometry_.cluster_count+2U));
    }
   }
   if(!next(cluster,&cluster))return false;
  }
  return false;
 }
 bool find_path_entry(const char* path,uint32_t* first,uint32_t* size,uint32_t* entry_sector,
                      uint32_t* entry_offset,char output_name[11U],uint8_t* output_attributes=nullptr) const noexcept {
  if(!mounted_||path==nullptr||path[0]!='/'||first==nullptr||size==nullptr)return false;
  uint32_t path_length=0U;while(path_length<256U&&path[path_length]!='\0')++path_length;
  if(path_length==256U)return false;
  uint32_t pos=1U,directory=geometry_.root_cluster;
  while(pos<path_length){
   while(pos<path_length&&path[pos]=='/')++pos;
   if(pos==path_length)return false;
   const uint32_t begin=pos;while(pos<path_length&&path[pos]!='/')++pos;
   const uint32_t component_length=pos-begin;char name[11U];
   if(!short_name(path+begin,component_length,name))return false;
   uint32_t found=0U,found_size=0U;uint8_t attributes=0U;
   const bool final=pos==path_length;
   if(!find_entry_in_directory(directory,name,&found,&found_size,
        final?entry_sector:nullptr,final?entry_offset:nullptr,&attributes))return false;
   if(final){
    if((attributes&0x10U)!=0U)return false;
    if(output_name!=nullptr)for(uint32_t i=0U;i<11U;++i)output_name[i]=name[i];
    if(output_attributes!=nullptr)*output_attributes=attributes;
    *first=found;*size=found_size;return true;
   }
   if((attributes&0x10U)==0U)return false;
   directory=found;
  }
  return false;
 }
 bool find_root_file(const char name[11],uint32_t* first,uint32_t* size,uint32_t* directory_sector=nullptr,uint32_t* directory_offset=nullptr) const noexcept {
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
     *size=le32(entry+28U);if(directory_sector!=nullptr)*directory_sector=lba+s;if(directory_offset!=nullptr)*directory_offset=off;return *size==0U||(*first>=2U&&*first<geometry_.cluster_count+2U);
    }
   }
   if(!next(cluster,&cluster))return false;
  }
  return false;
 }
};
}
#endif

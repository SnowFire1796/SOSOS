#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/file_service_protocol.hpp"
#include "sosos/vfs.hpp"
#include "sosos/fat32.hpp"
#include <stdint.h>
namespace {
struct OpenSlot { bool used;uint16_t generation;uint8_t access;char path[24U]; };
struct BlockContext { uint32_t marker; };
OpenSlot open_files[8U];
bool block_read(void*,uint64_t lba,uint32_t count,void* output) noexcept {
 return sosos::user::block_read(lba,static_cast<uint8_t*>(output),count).ok();
}
bool block_write(void*,uint64_t lba,uint32_t count,const void* input) noexcept {
 return sosos::user::block_write(lba,static_cast<const uint8_t*>(input),count).ok();
}
bool block_flush(void*) noexcept { return sosos::user::block_flush().ok(); }
uint64_t parse_handle(const char* text) noexcept {
 if(text==nullptr||text[0]=='\\0')return 0U;uint64_t value=0U;
 for(uint32_t i=0U;text[i]!='\\0';++i){const char c=text[i];if(c<'0'||c>'9')return 0U;const uint64_t digit=static_cast<uint64_t>(c-'0');if(value>(UINT64_MAX-digit)/10U)return 0U;value=value*10U+digit;}
 return value;
}
bool reply(uint64_t endpoint,uint16_t operation,uint32_t request_id,int32_t status,const void* payload,uint32_t bytes) noexcept {
 if(bytes>sosos::service::kMaxPayload||(bytes!=0U&&payload==nullptr))return false;
 alignas(8) uint8_t buffer[64U];
 auto* header=reinterpret_cast<sosos::service::MessageHeader*>(buffer);
 *header={sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::FileSystem),operation,request_id,bytes,status};
 const auto* source=static_cast<const uint8_t*>(payload);
 for(uint32_t i=0U;i<bytes;++i)buffer[sizeof(*header)+i]=source[i];
 return sosos::user::ipc_send(endpoint,buffer,static_cast<uint32_t>(sizeof(*header))+bytes).ok();
}
template<uint32_t N>
bool copy_path(char (&destination)[N],const char* source,uint32_t capacity) noexcept {
 if(!sosos::service::filesystem::terminated(source,capacity))return false;
 uint32_t i=0U;while(i<N&&i<capacity&&source[i]!='\\0'){destination[i]=source[i];++i;}
 if(i>=N||i>=capacity)return false;destination[i]='\\0';for(++i;i<N;++i)destination[i]='\\0';return true;
}
uint32_t make_handle(uint32_t index,uint16_t generation) noexcept {
 return (static_cast<uint32_t>(generation)<<16U)|(index+1U);
}
OpenSlot* decode(uint32_t handle) noexcept {
 const uint32_t slot=handle&0xFFFFU,generation=handle>>16U;
 if(slot==0U||slot>8U||generation==0U)return nullptr;
 OpenSlot& entry=open_files[slot-1U];
 return entry.used&&entry.generation==generation?&entry:nullptr;
}
void copy_entry_info(sosos::service::filesystem::InfoPayload* output,
                     const sosos::storage::fat32::Volume::DirectoryEntry& entry) noexcept {
 output->type=(entry.attributes&0x10U)!=0U?1U:2U;output->size=entry.size;
 for(uint32_t i=0U;i<sizeof(output->name);++i)output->name[i]='\\0';
 uint32_t n=0U;
 for(uint32_t i=0U;i<8U&&entry.short_name[i]!=' ';++i)output->name[n++]=entry.short_name[i];
 uint32_t ext=0U;for(uint32_t i=8U;i<11U&&entry.short_name[i]!=' ';++i)++ext;
 if(ext!=0U){output->name[n++]='.';for(uint32_t i=0U;i<ext;++i)output->name[n++]=entry.short_name[8U+i];}
}
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc<4U)return 40;
 const uint64_t manager=parse_handle(argv[1]),requests=parse_handle(argv[2]),responses=parse_handle(argv[3]);
 if(manager==0U||requests==0U||responses==0U)return 41;
 const auto self_id=sosos::user::process_self_id();if(!self_id.ok()||self_id.value<=0)return 45;
 uint16_t generation=static_cast<uint16_t>(static_cast<uint64_t>(self_id.value)&0xFFFFU);if(generation==0U)generation=1U;
 for(auto& slot:open_files){slot.used=false;slot.generation=generation;slot.access=0U;slot.path[0]='\\0';}
 sosos::user_abi::BlockInfo disk_info{};
 sosos::user::Result info_result{-2};
 for(uint32_t retry=0U;retry<100000U;++retry){
  info_result=sosos::user::block_info(&disk_info);
  if(info_result.value!=-2)break;
  (void)sosos::user::yield();
 }
 if(!info_result.ok()||disk_info.sector_size!=sosos::storage::kSectorBytes||disk_info.sector_count==0U)return 46;
 BlockContext block_context{1U};
 const sosos::storage::BlockDevice block{&block_context,disk_info.sector_count,disk_info.sector_size,block_read,block_write,block_flush};
 sosos::storage::fat32::Volume filesystem;
 if(!filesystem.mount(block,0U))return 47;
 sosos::storage::fat32::Volume::DirectoryEntry welcome_info{};
 static constexpr uint8_t welcome[]="SOSOS FAT32 FileSystem service";
 const bool welcome_exists=filesystem.stat_path("/README.TXT",&welcome_info);
 if(!welcome_exists||(welcome_info.attributes&0x10U)!=0U||welcome_info.size!=sizeof(welcome)-1U){
  if(welcome_exists){
   const bool removed=(welcome_info.attributes&0x10U)!=0U?
    filesystem.remove_directory("/README.TXT"):filesystem.remove_file("/README.TXT");
   if(!removed)return 42;
  }
  if(!filesystem.create_file("/README.TXT"))return 42;
  uint32_t offset=0U;
  while(offset<sizeof(welcome)-1U){
   uint32_t amount=static_cast<uint32_t>(sizeof(welcome)-1U)-offset;if(amount>12U)amount=12U;
   if(!filesystem.write_file_at("/README.TXT",offset,welcome+offset,amount))return 43;
   offset+=amount;
  }
 }
 const sosos::service::MessageHeader hello{sosos::service::kProtocolVersion,
  static_cast<uint16_t>(sosos::service::Service::FileSystem),
  static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
 bool hello_sent=false;
 for(uint32_t retry=0U;retry<100000U;++retry){
  if(sosos::user::ipc_send(manager,&hello,static_cast<uint32_t>(sizeof(hello))).ok()){hello_sent=true;break;}
  (void)sosos::user::yield();
 }
 if(!hello_sent){static constexpr char failure[]="SOSOS: FS FAIL: Hello send\\n";(void)sosos::user::console_write(failure,sizeof(failure)-1U);return 44;}
 static constexpr char started[]="SOSOS: PASS: Ring 3 filesystem service started\\n";
 (void)sosos::user::console_write(started,static_cast<uint32_t>(sizeof(started)-1U));
 for(;;){
  alignas(8) uint8_t buffer[64U];
  const auto received=sosos::user::ipc_receive(requests,buffer,sizeof(buffer));
  if(!received.ok()||received.value<static_cast<int64_t>(sizeof(sosos::service::MessageHeader)))continue;
  const auto* header=reinterpret_cast<const sosos::service::MessageHeader*>(buffer);
  if(!sosos::service::valid(*header)||header->service!=static_cast<uint16_t>(sosos::service::Service::FileSystem)||
     header->payload_bytes!=static_cast<uint32_t>(received.value)-sizeof(*header))continue;
  const auto operation=static_cast<sosos::service::Operation>(header->operation);
  if(operation==sosos::service::Operation::CrashTest&&header->request_id==0xF532U&&header->payload_bytes==0U){
   volatile uint64_t* invalid=reinterpret_cast<volatile uint64_t*>(static_cast<uintptr_t>(0x1000U));
   const uint64_t fault=*invalid;(void)fault;
  }
  int32_t status=-1;uint32_t reply_bytes=0U;alignas(8) uint8_t output[24U]{};
  switch(operation){
  case sosos::service::Operation::Create:{
   if(header->payload_bytes!=28U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::CreateRequest*>(buffer);
   char path[24U];if(request->type>1U||!copy_path(path,request->path,sizeof(request->path)))break;
   status=(request->type==0U?filesystem.create_directory(path):filesystem.create_file(path))?0:-1;break;
  }
  case sosos::service::Operation::Remove:{
   if(header->payload_bytes!=24U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::PathRequest*>(buffer);
   char path[24U];if(!copy_path(path,request->path,sizeof(request->path)))break;
   status=(filesystem.remove_file(path)||filesystem.remove_directory(path))?0:-1;break;
  }
  case sosos::service::Operation::Stat:{
   if(header->payload_bytes!=24U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::PathRequest*>(buffer);
   char path[24U];if(!copy_path(path,request->path,sizeof(request->path)))break;
   sosos::storage::fat32::Volume::DirectoryEntry entry{};
   if(filesystem.stat_path(path,&entry)){
    copy_entry_info(reinterpret_cast<sosos::service::filesystem::InfoPayload*>(output),entry);
    status=0;reply_bytes=sizeof(sosos::service::filesystem::InfoPayload);
   }break;
  }
  case sosos::service::Operation::Open:{
   if(header->payload_bytes!=28U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::OpenRequest*>(buffer);
   char path[24U];if(!copy_path(path,request->path,sizeof(request->path))||request->access==0U||request->access>3U)break;
   sosos::storage::fat32::Volume::DirectoryEntry entry{};
   if(!filesystem.stat_path(path,&entry)||(entry.attributes&0x10U)!=0U)break;
   for(uint32_t i=0U;i<8U;++i){
    if(open_files[i].used)continue;
    OpenSlot& slot=open_files[i];slot.used=true;slot.access=static_cast<uint8_t>(request->access);
    for(uint32_t j=0U;j<sizeof(slot.path);++j)slot.path[j]=path[j];
    const uint32_t handle=make_handle(i,slot.generation);
    for(uint32_t j=0U;j<sizeof(handle);++j)output[j]=reinterpret_cast<const uint8_t*>(&handle)[j];
    status=0;reply_bytes=sizeof(handle);break;
   }
   break;
  }
  case sosos::service::Operation::Close:{
   if(header->payload_bytes!=sizeof(uint32_t))break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::HandleRequest*>(buffer);
   OpenSlot* slot=decode(request->handle);if(slot==nullptr)break;
   slot->used=false;slot->access=0U;slot->path[0]='\\0';++slot->generation;if(slot->generation==0U)slot->generation=1U;
   status=0;break;
  }
  case sosos::service::Operation::Read:{
   if(header->payload_bytes!=12U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::ReadRequest*>(buffer);
   if(request->count>sosos::service::filesystem::kReadChunkBytes)break;
   OpenSlot* slot=decode(request->handle);if(slot==nullptr||(slot->access&static_cast<uint8_t>(sosos::storage::ReadAccess))==0U)break;
   uint32_t count=0U;
   if(filesystem.read_file_range(slot->path,request->offset,output,request->count,&count)){status=0;reply_bytes=count;}break;
  }
  case sosos::service::Operation::Write:{
   if(header->payload_bytes!=24U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::WriteRequest*>(buffer);
   if(request->count>sosos::service::filesystem::kWriteChunkBytes)break;
   OpenSlot* slot=decode(request->handle);if(slot==nullptr||(slot->access&static_cast<uint8_t>(sosos::storage::WriteAccess))==0U)break;
   status=filesystem.write_file_at(slot->path,request->offset,request->bytes,request->count)?0:-1;break;
  }
  case sosos::service::Operation::List:{
   if(header->payload_bytes!=28U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::ListRequest*>(buffer);
   char path[24U];if(!copy_path(path,request->path,sizeof(request->path)))break;
   sosos::storage::fat32::Volume::DirectoryEntry entry{};
   if(filesystem.list_directory(path,request->index,&entry)){
    copy_entry_info(reinterpret_cast<sosos::service::filesystem::InfoPayload*>(output),entry);
    status=0;reply_bytes=sizeof(sosos::service::filesystem::InfoPayload);
   }break;
  }
  default:break;
  }
  (void)reply(responses,header->operation,header->request_id,status,output,reply_bytes);
 }
}

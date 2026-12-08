#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/file_service_protocol.hpp"
#include "sosos/file_authorization.hpp"
#include "sosos/vfs.hpp"
#include "sosos/ramfs_vfs.hpp"
#include "sosos/fat32.hpp"
#include "sosos/vmm_paging.hpp"
#include <stdint.h>
namespace {
struct BlockContext { uint32_t marker; };
bool block_read(void*,uint64_t lba,uint32_t count,void* output) noexcept {
 return sosos::user::block_read(lba,static_cast<uint8_t*>(output),count).ok();
}
bool block_write(void*,uint64_t lba,uint32_t count,const void* input) noexcept {
 return sosos::user::block_write(lba,static_cast<const uint8_t*>(input),count).ok();
}
bool block_flush(void*) noexcept { return sosos::user::block_flush().ok(); }

struct HandleOwner { uint32_t handle; uint32_t process_id; uint32_t required_permission; uint8_t temporary_write; };
HandleOwner handle_owners[64U]{};
alignas(16) uint8_t replace_shared_buffer[8192U]{};
void wipe_replace_buffer(uint32_t bytes) noexcept {
 volatile uint8_t* buffer=replace_shared_buffer;
 for(uint32_t i=0U;i<bytes&&i<8192U;++i)buffer[i]=0U;
}
constexpr uint32_t kReadFiles=1U<<0U;
constexpr uint32_t kWriteFiles=1U<<1U;
constexpr uint32_t kLaunchApps=1U<<2U;
constexpr uint32_t kManageUsers=1U<<6U;
constexpr uint64_t kReplaceSharedBase=64ULL*1024ULL*1024ULL*1024ULL+320ULL*1024ULL*1024ULL;
bool has_permission(uint32_t pid,uint32_t permission) noexcept {
 const auto result=sosos::user::permission_check(pid,permission);
 return result.ok()&&result.value==1;
}
bool account_database_path(const char* path) noexcept {
 return sosos::service::filesystem::is_account_database_path(
  path,sosos::service::filesystem::kCanonicalPathBytes);
}
bool remember_handle(uint32_t handle,uint32_t pid,uint32_t required_permission,
                     bool temporary_write=false) noexcept {
 if(handle==0U||pid==0U)return false;
 for(auto& owner:handle_owners)if(owner.handle==0U){
  owner={handle,pid,required_permission,static_cast<uint8_t>(temporary_write?1U:0U)};return true;
 }
 return false;
}
bool owns_handle(uint32_t handle,uint32_t pid) noexcept {
 if(handle==0U||pid==0U)return false;
 for(const auto& owner:handle_owners)if(owner.handle==handle)return owner.process_id==pid;
 return false;
}
bool handle_permission_allowed(uint32_t handle,uint32_t pid) noexcept {
 for(const auto& owner:handle_owners)if(owner.handle==handle)
  return owner.process_id==pid&&
   (owner.required_permission==0U||has_permission(pid,owner.required_permission));
 return false;
}
void forget_handle(uint32_t handle) noexcept {
 for(auto& owner:handle_owners)if(owner.handle==handle){owner={};return;}
}
bool handle_write_allowed(uint32_t handle,uint32_t pid) noexcept {
 for(const auto& owner:handle_owners)if(owner.handle==handle&&owner.process_id==pid){
  if(owner.temporary_write!=0U)return has_permission(pid,kLaunchApps);
  if(owner.required_permission==kManageUsers)return has_permission(pid,kManageUsers);
  return has_permission(pid,kWriteFiles);
 }
 return false;
}
bool require_path_permission(uint32_t pid,const char* path,bool write) noexcept {
  if(account_database_path(path))return has_permission(pid,kManageUsers);
  if(write&&sosos::service::filesystem::is_protected_system_path(
      path,sosos::service::filesystem::kCanonicalPathBytes))
   return has_permission(pid,kManageUsers);
  if(write&&sosos::service::filesystem::is_temporary_path(
      path,sosos::service::filesystem::kCanonicalPathBytes))
   return has_permission(pid,kLaunchApps)||has_permission(pid,kWriteFiles);
  return has_permission(pid,write?kWriteFiles:kReadFiles);
 }
void reclaim_dead_handles(sosos::storage::Vfs& vfs) noexcept {
 for(auto& owner:handle_owners)if(owner.handle!=0U){
  const auto alive=sosos::user::process_alive(owner.process_id);
  if(!alive.ok()||alive.value==0){
   (void)vfs.close(owner.handle);owner={};
  }
 }
}

uint64_t parse_handle(const char* text) noexcept {
 if(text==nullptr||text[0]=='\0')return 0U;uint64_t value=0U;
 for(uint32_t i=0U;text[i]!='\0';++i){const char c=text[i];if(c<'0'||c>'9')return 0U;const uint64_t digit=static_cast<uint64_t>(c-'0');if(value>(UINT64_MAX-digit)/10U)return 0U;value=value*10U+digit;}
 return value;
}
void diagnostic(const char* text) noexcept {
 uint32_t length=0U;while(text[length]!=0)++length;
 (void)sosos::user::console_write(text,length);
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
 uint32_t i=0U;while(i<N&&i<capacity&&source[i]!='\0'){destination[i]=source[i];++i;}
 if(i>=N||i>=capacity)return false;destination[i]='\0';for(++i;i<N;++i)destination[i]='\0';return true;
}
void copy_info(sosos::service::filesystem::InfoPayload* output,const sosos::storage::FileInfo& input) noexcept {
 output->type=input.type;output->size=input.size;for(uint32_t i=0U;i<sizeof(output->name);++i)output->name[i]='\0';
}
void format_short_name(const char short_name[11U],char output[16U]) noexcept {
 for(uint32_t i=0U;i<16U;++i)output[i]='\0';
 uint32_t n=0U;for(uint32_t i=0U;i<8U&&short_name[i]!=' ';++i)output[n++]=short_name[i];
 uint32_t ext=0U;for(uint32_t i=8U;i<11U&&short_name[i]!=' ';++i)++ext;
 if(ext!=0U){output[n++]='.';for(uint32_t i=0U;i<ext;++i)output[n++]=short_name[8U+i];}
}
bool fat_stat(void* context,const char* path,sosos::storage::FileInfo* output) noexcept {
 if(context==nullptr||output==nullptr)return false;
 auto& volume=*static_cast<sosos::storage::fat32::Volume*>(context);
 sosos::storage::fat32::Volume::DirectoryEntry entry{};
 if(!volume.stat_path(path,&entry))return false;
 output->type=(entry.attributes&0x10U)!=0U?1U:2U;output->size=entry.size;output->opaque=entry.first_cluster;return true;
}
bool fat_read(void* context,const char* path,uint32_t offset,void* output,uint32_t capacity,uint32_t* bytes) noexcept {
 return context!=nullptr&&static_cast<sosos::storage::fat32::Volume*>(context)->read_file_range(path,offset,output,capacity,bytes);
}
bool fat_write(void* context,const char* path,uint32_t offset,const void* input,uint32_t bytes) noexcept {
 return context!=nullptr&&static_cast<sosos::storage::fat32::Volume*>(context)->write_file_at(path,offset,input,bytes);
}
bool fat_list(void* context,const char* path,uint32_t index,char* name,uint32_t capacity,sosos::storage::FileInfo* output) noexcept {
 if(context==nullptr||name==nullptr||output==nullptr)return false;
 sosos::storage::fat32::Volume::DirectoryEntry entry{};
 if(!static_cast<sosos::storage::fat32::Volume*>(context)->list_directory(path,index,&entry))return false;
 char formatted[16U];format_short_name(entry.short_name,formatted);
 uint32_t n=0U;while(n<sizeof(formatted)&&formatted[n]!='\0')++n;if(n+1U>capacity)return false;
 for(uint32_t i=0U;i<=n;++i)name[i]=formatted[i];
 output->type=(entry.attributes&0x10U)!=0U?1U:2U;output->size=entry.size;output->opaque=entry.first_cluster;return true;
}
bool fat_create(void* context,const char* path,uint32_t type) noexcept {
 if(context==nullptr||type>1U)return false;auto& volume=*static_cast<sosos::storage::fat32::Volume*>(context);
 return type==0U?volume.create_directory(path):volume.create_file(path);
}
bool fat_replace(void* context,const char* path,const void* input,uint32_t bytes) noexcept {
 if(context==nullptr||path==nullptr)return false;
 auto& volume=*static_cast<sosos::storage::fat32::Volume*>(context);
 sosos::storage::fat32::Volume::DirectoryEntry entry{};
 if(volume.stat_path(path,&entry)){
  if((entry.attributes&0x10U)!=0U)return false;
 }else if(!volume.create_file(path)){
  return false;
 }
 return volume.write_file(path,input,bytes);
}
bool fat_remove(void* context,const char* path) noexcept {
 if(context==nullptr)return false;auto& volume=*static_cast<sosos::storage::fat32::Volume*>(context);
 return volume.remove_file(path)||volume.remove_directory(path);
}
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc<4U)return 40;
 const uint64_t manager=parse_handle(argv[1]),requests=parse_handle(argv[2]),responses=parse_handle(argv[3]);
 if(manager==0U||requests==0U||responses==0U)return 41;
 const auto self_id=sosos::user::process_self_id();if(!self_id.ok()||self_id.value<=0)return 45;
 uint16_t generation=static_cast<uint16_t>(static_cast<uint64_t>(self_id.value)&0xFFFFU);if(generation==0U)generation=1U;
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
 sosos::storage::RamFs<8U,256U,15U> ramfs;
 sosos::storage::Vfs vfs(generation);
 const sosos::storage::FileSystemOps fat_ops{fat_stat,fat_read,fat_write,fat_list,fat_create,fat_remove,fat_replace};
 const auto ram_ops=sosos::storage::ramfs_operations<8U,256U,15U>();
 if(!vfs.mount("/",&filesystem,fat_ops)||!vfs.mount("/tmp",&ramfs,ram_ops))return 48;
 // Startup is read-only with respect to the persistent volume.
 // Persistent create/write behavior is exercised through the FileSystem IPC tests.
 const sosos::service::MessageHeader hello{sosos::service::kProtocolVersion,
  static_cast<uint16_t>(sosos::service::Service::FileSystem),
  static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
 bool hello_sent=false;
 for(uint32_t retry=0U;retry<100000U;++retry){
  if(sosos::user::ipc_send(manager,&hello,static_cast<uint32_t>(sizeof(hello))).ok()){hello_sent=true;break;}
  (void)sosos::user::yield();
 }
 if(!hello_sent){static constexpr char failure[]="SOSOS: FS FAIL: Hello send\n";(void)sosos::user::console_write(failure,sizeof(failure)-1U);return 44;}
 static constexpr char started[]="SOSOS: PASS: Ring 3 filesystem service started\n";
 (void)sosos::user::console_write(started,static_cast<uint32_t>(sizeof(started)-1U));
 for(;;){
  alignas(8) uint8_t buffer[64U];
  uint32_t sender_pid=0U;
  const auto received=sosos::user::ipc_receive_from(requests,buffer,sizeof(buffer),&sender_pid);
  if(!received.ok()||received.value<static_cast<int64_t>(sizeof(sosos::service::MessageHeader)))continue;
  const auto* header=reinterpret_cast<const sosos::service::MessageHeader*>(buffer);
  if(!sosos::service::valid(*header)||header->service!=static_cast<uint16_t>(sosos::service::Service::FileSystem)||
     header->payload_bytes!=static_cast<uint32_t>(received.value)-sizeof(*header))continue;
  const auto operation=static_cast<sosos::service::Operation>(header->operation);
  if(sender_pid==0U)continue;
  uint64_t reply_endpoint=responses;
  if(operation==sosos::service::Operation::ReplaceShared){
   if(header->payload_bytes!=sizeof(sosos::service::filesystem::ReplaceSharedRequest)-sizeof(*header))continue;
   const auto* replacement=reinterpret_cast<const sosos::service::filesystem::ReplaceSharedRequest*>(buffer);
   reply_endpoint=static_cast<uint64_t>(replacement->response_endpoint_low)|
    (static_cast<uint64_t>(replacement->response_endpoint_high)<<32U);
   if(reply_endpoint==0U)continue;
  }else if(header->payload_bytes>=sizeof(sosos::service::filesystem::RequestRouting)){
   sosos::service::filesystem::RequestRouting routing{};
   for(uint32_t i=0U;i<sizeof(routing);++i)
    reinterpret_cast<uint8_t*>(&routing)[i]=buffer[sizeof(*header)+i];
   if(routing.magic==sosos::service::filesystem::kRequestRoutingMagic){
    const uint64_t routed=sosos::service::filesystem::routed_response_endpoint(routing);
    if(routed==0U)continue;
    reply_endpoint=routed;
   }
  }
  if(operation==sosos::service::Operation::CrashTest&&header->request_id==0xF532U&&header->payload_bytes==0U){
   volatile uint64_t* invalid=reinterpret_cast<volatile uint64_t*>(static_cast<uintptr_t>(0x1000U));
   const uint64_t fault=*invalid;(void)fault;
  }
  int32_t status=-1;uint32_t reply_bytes=0U;alignas(8) uint8_t output[24U]{};
  switch(operation){
  case sosos::service::Operation::Create:{
   if(header->payload_bytes!=40U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::CreateRequest*>(buffer);
   char path[24U];if(request->type>1U||!copy_path(path,request->path,sizeof(request->path))||
      !require_path_permission(sender_pid,path,true))break;
   status=vfs.create(path,request->type)?0:-1;break;
  }
  case sosos::service::Operation::Remove:{
   if(header->payload_bytes!=36U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::PathRequest*>(buffer);
   char path[24U];if(!copy_path(path,request->path,sizeof(request->path))||
      !require_path_permission(sender_pid,path,true))break;
   status=vfs.remove(path)?0:-1;break;
  }
  case sosos::service::Operation::Stat:{
   if(header->payload_bytes!=36U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::PathRequest*>(buffer);
   char path[24U];if(!copy_path(path,request->path,sizeof(request->path))||
      !require_path_permission(sender_pid,path,false))break;
   sosos::storage::FileInfo info{};
   if(vfs.stat(path,&info)){copy_info(reinterpret_cast<sosos::service::filesystem::InfoPayload*>(output),info);
    status=0;reply_bytes=sizeof(sosos::service::filesystem::InfoPayload);}
   break;
  }
  case sosos::service::Operation::Open:{
   if(header->payload_bytes!=40U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::OpenRequest*>(buffer);
   char path[24U];if(!copy_path(path,request->path,sizeof(request->path))||request->access==0U||request->access>3U||
      !require_path_permission(sender_pid,path,(request->access&2U)!=0U)||
      ((request->access&1U)!=0U&&!has_permission(sender_pid,kReadFiles)))break;
   const uint32_t handle=vfs.open(path,static_cast<uint8_t>(request->access));
   if(handle!=0U){
    const bool temporary_write=(request->access&2U)!=0U&&
     sosos::service::filesystem::is_temporary_path(path,sosos::service::filesystem::kCanonicalPathBytes)&&
     !has_permission(sender_pid,kWriteFiles);
    const uint32_t required_permission=(account_database_path(path)||
     ((request->access&2U)!=0U&&sosos::service::filesystem::is_protected_system_path(
       path,sosos::service::filesystem::kCanonicalPathBytes)))?kManageUsers:0U;
    if(!remember_handle(handle,sender_pid,required_permission,temporary_write)){(void)vfs.close(handle);break;}
    for(uint32_t j=0U;j<sizeof(handle);++j)output[j]=reinterpret_cast<const uint8_t*>(&handle)[j];
    status=0;reply_bytes=sizeof(handle);
   }
   break;
  }
  case sosos::service::Operation::Close:{
   if(header->payload_bytes!=16U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::HandleRequest*>(buffer);
   if(!owns_handle(request->handle,sender_pid))break;
   status=vfs.close(request->handle)?0:-1;if(status==0)forget_handle(request->handle);break;
  }
  case sosos::service::Operation::Read:{
   if(header->payload_bytes!=24U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::ReadRequest*>(buffer);
   if(request->count>sosos::service::filesystem::kReadChunkBytes||!owns_handle(request->handle,sender_pid)||!handle_permission_allowed(request->handle,sender_pid)||
      !has_permission(sender_pid,kReadFiles))break;
   uint32_t count=0U;
   if(vfs.read(request->handle,request->offset,output,request->count,&count)){status=0;reply_bytes=count;}
   break;
  }
  case sosos::service::Operation::Write:{
   if(header->payload_bytes!=36U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::WriteRequest*>(buffer);
   if(request->count>sosos::service::filesystem::kWriteChunkBytes||!owns_handle(request->handle,sender_pid)||!handle_permission_allowed(request->handle,sender_pid)||
      !handle_write_allowed(request->handle,sender_pid))break;
   status=vfs.write(request->handle,request->offset,request->bytes,request->count)?0:-1;break;
  }
  case sosos::service::Operation::List:{
   if(header->payload_bytes!=40U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::ListRequest*>(buffer);
   char path[24U];if(!copy_path(path,request->path,sizeof(request->path))||
      !require_path_permission(sender_pid,path,false))break;
   sosos::storage::FileInfo info{};char name[16U]{};
   if(vfs.list(path,request->index,name,sizeof(name),&info)){
    auto* result=reinterpret_cast<sosos::service::filesystem::InfoPayload*>(output);
    copy_info(result,info);for(uint32_t i=0U;i<sizeof(result->name);++i)result->name[i]=name[i];
    status=0;reply_bytes=sizeof(*result);
   }
   break;
  }
  case sosos::service::Operation::ReplaceShared:{
   diagnostic("SOSOS: DEBUG: FileSystem ReplaceShared received\n");
   if(header->payload_bytes!=sizeof(sosos::service::filesystem::ReplaceSharedRequest)-sizeof(*header))break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::ReplaceSharedRequest*>(buffer);
   const uint64_t requested_response_endpoint=
    static_cast<uint64_t>(request->response_endpoint_low)|
    (static_cast<uint64_t>(request->response_endpoint_high)<<32U);
   if(requested_response_endpoint==0U)break;
   // ReplaceShared carries an explicit per-request reply capability.
   reply_endpoint=requested_response_endpoint;
   char path[24U];
   if(!copy_path(path,request->path,sizeof(request->path))||!require_path_permission(sender_pid,path,true)||
      request->shared_handle==0U||
      request->bytes==0U||request->bytes>8192U)break;
   diagnostic("SOSOS: DEBUG: FileSystem validating ReplaceShared buffer\n");
   sosos::user_abi::SharedInfo shared{};
   const uint32_t required_pages=(request->bytes+4095U)/4096U;
   constexpr uint64_t map_permissions=sosos::vmm::kUser|sosos::vmm::kNoExecute;
   if(!sosos::user::shared_info(request->shared_handle,&shared).ok()||
      shared.owner_pid!=sender_pid||shared.page_count!=required_pages||
      shared.mapping_base!=0U)break;
   if(!sosos::user::shared_map(request->shared_handle,0U,kReplaceSharedBase,map_permissions).ok()||
      !sosos::user::shared_info(request->shared_handle,&shared).ok()||
      shared.owner_pid!=sender_pid||shared.page_count!=required_pages||
      shared.mapping_base!=kReplaceSharedBase)break;
   diagnostic("SOSOS: DEBUG: FileSystem ReplaceShared mapping validated\n");
    if(!sosos::user::shared_pin(request->shared_handle).ok()){status=-1;break;}
   diagnostic("SOSOS: DEBUG: FileSystem ReplaceShared pinned buffer\n");
    const auto* shared_bytes=reinterpret_cast<const volatile uint8_t*>(
      static_cast<uintptr_t>(kReplaceSharedBase));
   for(uint32_t i=0U;i<request->bytes;++i)replace_shared_buffer[i]=shared_bytes[i];
   bool unpinned=false;
   for(uint32_t attempt=0U;attempt<8U&&!unpinned;++attempt){
    unpinned=sosos::user::shared_unpin(request->shared_handle).ok();
    if(!unpinned)(void)sosos::user::yield();
   }
   if(!unpinned){
    wipe_replace_buffer(request->bytes);
    status=-1;break;
   }
   diagnostic("SOSOS: DEBUG: FileSystem committing ReplaceShared to VFS\n");
    status=vfs.replace(path,replace_shared_buffer,request->bytes)?0:-1;
   diagnostic(status==0?"SOSOS: DEBUG: FileSystem VFS ReplaceShared succeeded\n":
        "SOSOS: DEBUG: FileSystem VFS ReplaceShared failed\n");
    wipe_replace_buffer(request->bytes);
   break;
  }
  default:break;
  }
  if(operation==sosos::service::Operation::ReplaceShared)
    diagnostic("SOSOS: DEBUG: FileSystem sending ReplaceShared reply\n");
   (void)reply(reply_endpoint,header->operation,header->request_id,status,output,reply_bytes);
  reclaim_dead_handles(vfs);
 }
}

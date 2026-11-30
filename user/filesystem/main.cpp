#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/file_service_protocol.hpp"
#include "sosos/ramfs_vfs.hpp"
#include "sosos/vfs.hpp"
#include <stdint.h>
namespace {
uint64_t parse_handle(const char* text) noexcept {
 if(text==nullptr||text[0]=='\0')return 0U;uint64_t value=0U;
 for(uint32_t i=0U;text[i]!='\0';++i){const char c=text[i];if(c<'0'||c>'9')return 0U;const uint64_t digit=static_cast<uint64_t>(c-'0');if(value>(UINT64_MAX-digit)/10U)return 0U;value=value*10U+digit;}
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
 uint32_t i=0U;while(i<N&&i<capacity&&source[i]!='\0'){destination[i]=source[i];++i;}
 if(i>=N||i>=capacity)return false;destination[i]='\0';return true;
}
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc<4U)return 40;
 const uint64_t manager=parse_handle(argv[1]),requests=parse_handle(argv[2]),responses=parse_handle(argv[3]);
 if(manager==0U||requests==0U||responses==0U)return 41;
 sosos::storage::RamFs<7U,4096U,15U> filesystem;
 sosos::storage::Vfs vfs;
 if(!vfs.mount("/",&filesystem,sosos::storage::ramfs_operations<8U,128U,15U>()))return 42;
 (void)vfs.create("/README.TXT",1U);
 static constexpr char welcome[]="SOSOS RAMFS service";
 (void)vfs.write("/README.TXT",0U,welcome,static_cast<uint32_t>(sizeof(welcome)-1U));
 const sosos::service::MessageHeader hello{sosos::service::kProtocolVersion,
  static_cast<uint16_t>(sosos::service::Service::FileSystem),
  static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
 bool hello_sent=false;
 for(uint32_t retry=0U;retry<100000U;++retry){
  if(sosos::user::ipc_send(manager,&hello,static_cast<uint32_t>(sizeof(hello))).ok()){hello_sent=true;break;}
  (void)sosos::user::yield();
 }
 if(!hello_sent)return 43;
 static constexpr char started[]="SOSOS: PASS: Ring 3 filesystem service started\n";
 (void)sosos::user::console_write(started,static_cast<uint32_t>(sizeof(started)-1U));
 for(;;){
  alignas(8) uint8_t buffer[64U];
  const auto received=sosos::user::ipc_receive(requests,buffer,sizeof(buffer));
  if(!received.ok()||received.value<static_cast<int64_t>(sizeof(sosos::service::MessageHeader)))continue;
  const auto* header=reinterpret_cast<const sosos::service::MessageHeader*>(buffer);
  if(!sosos::service::valid(*header)||header->service!=static_cast<uint16_t>(sosos::service::Service::FileSystem)||
     header->payload_bytes!=static_cast<uint32_t>(received.value)-sizeof(*header))continue;
  const auto operation=static_cast<sosos::service::Operation>(header->operation);
  int32_t status=-1;uint32_t reply_bytes=0U;alignas(8) uint8_t output[24U];
  switch(operation){
  case sosos::service::Operation::Create:{
   if(header->payload_bytes!=sizeof(uint32_t)+20U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::CreateRequest*>(buffer);
   char path[24U];if(!sosos::service::filesystem::terminated(request->path,sizeof(request->path)))break;
   if(!copy_path(path,request->path,sizeof(request->path)))break;
   status=vfs.create(path,request->type)?0:-1;break;
  }
  case sosos::service::Operation::Remove:{
   if(header->payload_bytes!=24U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::PathRequest*>(buffer);
   char path[24U];if(!copy_path(path,request->path,sizeof(request->path)))break;
   status=vfs.remove(path)?0:-1;break;
  }
  case sosos::service::Operation::Stat:{
   if(header->payload_bytes!=24U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::PathRequest*>(buffer);
   char path[24U];if(!copy_path(path,request->path,sizeof(request->path)))break;
   sosos::storage::FileInfo info;
   if(vfs.stat(path,&info)){
    auto* result=reinterpret_cast<sosos::service::filesystem::InfoPayload*>(output);
    result->type=info.type;result->size=info.size;
    for(uint32_t i=0U;i<sizeof(result->name);++i)result->name[i]=0;
    status=0;reply_bytes=sizeof(*result);
   }break;
  }
  case sosos::service::Operation::Open:{
   if(header->payload_bytes!=24U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::OpenRequest*>(buffer);
   char path[24U];if(!copy_path(path,request->path,sizeof(request->path))||request->access>3U)break;
   const auto handle=vfs.open(path,static_cast<uint8_t>(request->access));
   if(handle!=0U){*reinterpret_cast<uint32_t*>(output)=handle;status=0;reply_bytes=sizeof(uint32_t);}break;
  }
  case sosos::service::Operation::Close:{
   if(header->payload_bytes!=sizeof(uint32_t))break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::HandleRequest*>(buffer);
   status=vfs.close(request->handle)?0:-1;break;
  }
  case sosos::service::Operation::Read:{
   if(header->payload_bytes!=12U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::ReadRequest*>(buffer);
   if(request->count>sosos::service::filesystem::kReadChunkBytes)break;
   uint32_t count=0U;
   if(vfs.read(request->handle,request->offset,output,request->count,&count)){status=0;reply_bytes=count;}break;
  }
  case sosos::service::Operation::Write:{
   if(header->payload_bytes!=24U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::WriteRequest*>(buffer);
   if(request->count>sosos::service::filesystem::kWriteChunkBytes)break;
   status=vfs.write(request->handle,request->offset,request->bytes,request->count)?0:-1;break;
  }
  case sosos::service::Operation::List:{
   if(header->payload_bytes!=16U)break;
   const auto* request=reinterpret_cast<const sosos::service::filesystem::ListRequest*>(buffer);
   char path[16U];if(!copy_path(path,request->path,sizeof(request->path)))break;
   sosos::storage::FileInfo info;char name[16U];for(uint32_t i=0U;i<sizeof(name);++i)name[i]='\0';
   if(vfs.list(path,request->index,name,sizeof(name),&info)){
    auto* result=reinterpret_cast<sosos::service::filesystem::InfoPayload*>(output);
    result->type=info.type;result->size=info.size;
    for(uint32_t i=0U;i<sizeof(result->name);++i)result->name[i]=name[i];
    status=0;reply_bytes=sizeof(*result);
   }break;
  }
  default:break;
  }
  (void)reply(responses,header->operation,header->request_id,status,output,reply_bytes);
 }
}

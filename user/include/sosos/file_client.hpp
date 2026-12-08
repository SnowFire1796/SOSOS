#ifndef SOSOS_FILE_CLIENT_HPP
#define SOSOS_FILE_CLIENT_HPP
#include "sosos/runtime.hpp"
#include "sosos/file_service_protocol.hpp"
#include <stdint.h>
namespace sosos::user {
class FileClient {
public:
 FileClient(uint64_t request_endpoint,uint64_t response_endpoint) noexcept
  :request_endpoint_(request_endpoint),response_endpoint_(response_endpoint){}
 bool stat(const char* path,service::filesystem::InfoPayload* info) noexcept {
  if(info==nullptr)return false;service::filesystem::PathRequest request;
  if(!copy_path(request.path,path))return false;
  request.routing=service::filesystem::make_request_routing(response_endpoint_);
  const uint32_t id=next_id();request.header=service::filesystem::make_header(service::Operation::Stat,id,sizeof(request)-sizeof(request.header));
  uint8_t payload[24U];uint32_t bytes=0U;
  if(!transact(&request,sizeof(request),id,service::Operation::Stat,payload,sizeof(payload),&bytes)||bytes!=sizeof(*info))return false;
  copy_bytes(info,payload,sizeof(*info));return true;
 }
 bool create(const char* path,uint32_t type) noexcept {
  service::filesystem::CreateRequest request;
  if(!copy_path(request.path,path))return false;
  request.routing=service::filesystem::make_request_routing(response_endpoint_);
  request.type=type;const uint32_t id=next_id();request.header=service::filesystem::make_header(service::Operation::Create,id,sizeof(request)-sizeof(request.header));
  return transact(&request,sizeof(request),id,service::Operation::Create,nullptr,0U,nullptr);
 }
 bool remove(const char* path) noexcept {
  service::filesystem::PathRequest request;
  if(!copy_path(request.path,path))return false;
  request.routing=service::filesystem::make_request_routing(response_endpoint_);
  const uint32_t id=next_id();request.header=service::filesystem::make_header(service::Operation::Remove,id,sizeof(request)-sizeof(request.header));
  return transact(&request,sizeof(request),id,service::Operation::Remove,nullptr,0U,nullptr);
 }
 bool list(const char* path,uint32_t index,service::filesystem::InfoPayload* info) noexcept {
  if(info==nullptr)return false;service::filesystem::ListRequest request;
  if(!copy_path(request.path,path))return false;
  request.routing=service::filesystem::make_request_routing(response_endpoint_);
  request.index=index;const uint32_t id=next_id();request.header=service::filesystem::make_header(service::Operation::List,id,sizeof(request)-sizeof(request.header));
  uint8_t payload[24U];uint32_t bytes=0U;
  if(!transact(&request,sizeof(request),id,service::Operation::List,payload,sizeof(payload),&bytes)||bytes!=sizeof(*info))return false;
  copy_bytes(info,payload,sizeof(*info));return true;
 }
 bool open(const char* path,uint32_t access,uint32_t* handle) noexcept {
  if(handle==nullptr)return false;service::filesystem::OpenRequest request;
  if(!copy_path(request.path,path))return false;
  request.routing=service::filesystem::make_request_routing(response_endpoint_);
  request.access=access;const uint32_t id=next_id();request.header=service::filesystem::make_header(service::Operation::Open,id,sizeof(request)-sizeof(request.header));
  uint8_t payload[4U];uint32_t bytes=0U;
  if(!transact(&request,sizeof(request),id,service::Operation::Open,payload,sizeof(payload),&bytes)||bytes!=sizeof(uint32_t))return false;
  *handle=static_cast<uint32_t>(payload[0])|(static_cast<uint32_t>(payload[1])<<8U)|(static_cast<uint32_t>(payload[2])<<16U)|(static_cast<uint32_t>(payload[3])<<24U);
  return *handle!=0U;
 }
 bool replace_shared(const char* path,uint32_t bytes,uint64_t shared_handle,
                     uint32_t filesystem_pid) noexcept {
  if(bytes==0U||bytes>8192U||shared_handle==0U||filesystem_pid<=1U)
   return false;
  service::filesystem::ReplaceSharedRequest request{};
  if(!copy_path(request.path,path))return false;
  diagnostic("SOSOS: DEBUG: FileClient ReplaceShared granting shared buffer\\n");
  if(!sosos::user::shared_grant(shared_handle,filesystem_pid).ok()){
   diagnostic("SOSOS: DEBUG: FileClient ReplaceShared grant failed\\n");return false;
  }
  diagnostic("SOSOS: DEBUG: FileClient ReplaceShared grant succeeded\\n");
  request.bytes=bytes;
  request.response_endpoint_low=static_cast<uint32_t>(response_endpoint_);
  request.response_endpoint_high=static_cast<uint32_t>(response_endpoint_>>32U);
  request.shared_handle=shared_handle;
  const uint32_t id=next_id();
  request.header=service::filesystem::make_header(service::Operation::ReplaceShared,
      id,sizeof(request)-sizeof(request.header));
  diagnostic("SOSOS: DEBUG: FileClient ReplaceShared transaction starting\\n");
  const bool replaced=transact(&request,sizeof(request),id,service::Operation::ReplaceShared,
                  nullptr,0U,nullptr);
  diagnostic(replaced?"SOSOS: DEBUG: FileClient ReplaceShared transaction succeeded\\n":
                      "SOSOS: DEBUG: FileClient ReplaceShared transaction failed\\n");
  return replaced;
 }
 bool close(uint32_t handle) noexcept {
  service::filesystem::HandleRequest request;request.routing=service::filesystem::make_request_routing(response_endpoint_);request.handle=handle;
  const uint32_t id=next_id();request.header=service::filesystem::make_header(service::Operation::Close,id,sizeof(request)-sizeof(request.header));
  return transact(&request,sizeof(request),id,service::Operation::Close,nullptr,0U,nullptr);
 }
 bool read(uint32_t handle,uint32_t offset,uint8_t* output,uint32_t capacity,uint32_t* bytes_read) noexcept {
  if(output==nullptr||bytes_read==nullptr||capacity>service::filesystem::kReadChunkBytes)return false;
  service::filesystem::ReadRequest request;request.routing=service::filesystem::make_request_routing(response_endpoint_);request.handle=handle;request.offset=offset;request.count=capacity;
  const uint32_t id=next_id();request.header=service::filesystem::make_header(service::Operation::Read,id,sizeof(request)-sizeof(request.header));
  uint32_t bytes=0U;
  if(!transact(&request,sizeof(request),id,service::Operation::Read,output,capacity,&bytes))return false;
  *bytes_read=bytes;return true;
 }
 bool write(uint32_t handle,uint32_t offset,const uint8_t* input,uint32_t count) noexcept {
  if((input==nullptr&&count!=0U)||count>service::filesystem::kWriteChunkBytes)return false;
  service::filesystem::WriteRequest request;request.routing=service::filesystem::make_request_routing(response_endpoint_);
  for(uint32_t i=0U;i<service::filesystem::kWriteChunkBytes;++i)request.bytes[i]=0U;
  request.handle=handle;request.offset=offset;request.count=count;
  for(uint32_t i=0U;i<count;++i)request.bytes[i]=input[i];
  const uint32_t id=next_id();request.header=service::filesystem::make_header(service::Operation::Write,id,sizeof(request)-sizeof(request.header));
  return transact(&request,sizeof(request),id,service::Operation::Write,nullptr,0U,nullptr);
 }
private:
 static void diagnostic(const char* text) noexcept {
  uint32_t length=0U;while(text[length]!='\\0')++length;
  (void)sosos::user::console_write(text,length);
 }

 uint64_t request_endpoint_;uint64_t response_endpoint_;
 static uint32_t& request_sequence() noexcept {
  static uint32_t sequence=0U;return sequence;
 }
 uint32_t next_id() noexcept {
  uint32_t& sequence=request_sequence();
  if(sequence==0U){
   const auto self=sosos::user::process_self_id();
   const uint32_t pid=self.ok()&&self.value>0&&self.value<=UINT32_MAX?
       static_cast<uint32_t>(self.value):1U;
   sequence=((pid&0xFFFFU)<<16U)|1U;
   if(sequence==0U)sequence=1U;
  }
  const uint32_t result=sequence++;
  if(sequence==0U)sequence=1U;
  return result;
 }
 static void copy_bytes(void* destination,const uint8_t* source,uint32_t count) noexcept {
  auto* output=static_cast<uint8_t*>(destination);for(uint32_t i=0U;i<count;++i)output[i]=source[i];
 }
 template<uint32_t N>
 static bool copy_path(char (&destination)[N],const char* source) noexcept {
  if(source==nullptr)return false;uint32_t i=0U;
  for(;i<N&&source[i]!='\0';++i)destination[i]=source[i];
  if(i==N)return false;destination[i]='\0';for(++i;i<N;++i)destination[i]='\0';return true;
 }
 bool transact(const void* request,uint32_t request_bytes,uint32_t id,service::Operation operation,
               uint8_t* payload,uint32_t capacity,uint32_t* payload_bytes) noexcept {
  if(request_endpoint_==0U||response_endpoint_==0U||request==nullptr||
     request_bytes<sizeof(service::MessageHeader)||request_bytes>64U||
     capacity>service::kMaxPayload||(capacity!=0U&&payload==nullptr))return false;
  if(operation==service::Operation::ReplaceShared)
   diagnostic("SOSOS: DEBUG: FileClient sending ReplaceShared IPC request\\n");
  const auto sent=syscall(9U,request_endpoint_,reinterpret_cast<uint64_t>(request),request_bytes,1000U);
  if(!sent.ok()){
   if(operation==service::Operation::ReplaceShared)
    diagnostic("SOSOS: DEBUG: FileClient ReplaceShared IPC send failed\\n");
   return false;
  }
  if(operation==service::Operation::ReplaceShared)
   diagnostic("SOSOS: DEBUG: FileClient ReplaceShared IPC request sent\\n");
  alignas(8) uint8_t response[64U];
  // A shared endpoint can retain late replies from timed-out requests or a
  // restarted FileSystem. Ignore unrelated replies rather than poisoning the
  // next transaction; request IDs are unique across FileClient instances in
  // this process.
  for(uint32_t attempt=0U;attempt<16U;++attempt){
   if(operation==service::Operation::ReplaceShared)
    diagnostic("SOSOS: DEBUG: FileClient waiting for ReplaceShared IPC reply\\n");
   const auto received=syscall(10U,response_endpoint_,reinterpret_cast<uint64_t>(response),sizeof(response),1000U);
   if(!received.ok()||received.value<static_cast<int64_t>(sizeof(service::MessageHeader))){
    if(operation==service::Operation::ReplaceShared)
     diagnostic("SOSOS: DEBUG: FileClient ReplaceShared IPC receive failed\\n");
    return false;
   }
   const auto* header=reinterpret_cast<const service::MessageHeader*>(response);
   if(!service::valid(*header)||header->service!=static_cast<uint16_t>(service::Service::FileSystem)||
      header->operation!=static_cast<uint16_t>(operation)||header->request_id!=id)continue;
   if(operation==service::Operation::ReplaceShared)
    diagnostic(header->status==0?"SOSOS: DEBUG: FileClient received successful ReplaceShared reply\\n":
                                  "SOSOS: DEBUG: FileClient received failed ReplaceShared reply\\n");
   if(header->status!=0||
      header->payload_bytes!=static_cast<uint32_t>(received.value)-sizeof(*header)||
      header->payload_bytes>capacity||(header->payload_bytes!=0U&&payload==nullptr))return false;
   if(payload_bytes!=nullptr)*payload_bytes=header->payload_bytes;
   if(payload!=nullptr)copy_bytes(payload,response+sizeof(*header),header->payload_bytes);
   return true;
  }
  return false;
 }
};
}
#endif

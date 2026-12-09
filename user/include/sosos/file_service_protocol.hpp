#ifndef SOSOS_FILE_SERVICE_PROTOCOL_HPP
#define SOSOS_FILE_SERVICE_PROTOCOL_HPP
#include "sosos/service_protocol.hpp"
#include <stdint.h>
namespace sosos::service::filesystem {
inline constexpr uint32_t kPathBytes=24U;
inline constexpr uint32_t kReadChunkBytes=24U;
inline constexpr uint32_t kWriteChunkBytes=12U;
inline constexpr uint32_t kRequestRoutingMagic=0x46535250U;
struct RequestRouting { uint32_t magic;uint8_t response_endpoint_le[8U]; };
inline RequestRouting make_request_routing(uint64_t endpoint) noexcept {
 RequestRouting routing{};routing.magic=kRequestRoutingMagic;
 for(uint32_t i=0U;i<8U;++i)
  routing.response_endpoint_le[i]=static_cast<uint8_t>(endpoint>>(i*8U));
 return routing;
}
inline uint64_t routed_response_endpoint(const RequestRouting& routing) noexcept {
 uint64_t endpoint=0U;
 for(uint32_t i=0U;i<8U;++i)
  endpoint|=static_cast<uint64_t>(routing.response_endpoint_le[i])<<(i*8U);
 return endpoint;
}
struct PathRequest { MessageHeader header;RequestRouting routing;char path[kPathBytes]; };
struct CreateRequest { MessageHeader header;RequestRouting routing;uint32_t type;char path[24U]; };
struct OpenRequest { MessageHeader header;RequestRouting routing;uint32_t access;char path[24U]; };
struct HandleRequest { MessageHeader header;RequestRouting routing;uint32_t handle; };
struct ReadRequest { MessageHeader header;RequestRouting routing;uint32_t handle;uint32_t offset;uint32_t count; };
struct WriteRequest { MessageHeader header;RequestRouting routing;uint32_t handle;uint32_t offset;uint32_t count;uint8_t bytes[kWriteChunkBytes]; };
struct ListRequest { MessageHeader header;RequestRouting routing;char path[24U];uint32_t index; };
struct ReplaceSharedRequest {
 MessageHeader header;uint32_t bytes;uint32_t response_endpoint_low;
 uint32_t response_endpoint_high;uint64_t shared_handle;char path[24U];
};
struct InfoPayload { uint32_t type;uint32_t size;char name[16U]; };
inline MessageHeader make_header(Operation operation,uint32_t request_id,uint32_t payload_bytes) noexcept {
 return {kProtocolVersion,static_cast<uint16_t>(Service::FileSystem),static_cast<uint16_t>(operation),request_id,payload_bytes,0};
}
inline bool terminated(const char* value,uint32_t capacity) noexcept {
 if(value==nullptr||capacity==0U)return false;
 for(uint32_t i=0U;i<capacity;++i)if(value[i]=='\0')return true;
 return false;
}
static_assert(sizeof(MessageHeader)==20U);
static_assert(sizeof(RequestRouting)==12U);
static_assert(sizeof(PathRequest)==56U);
static_assert(sizeof(CreateRequest)==60U);
static_assert(sizeof(OpenRequest)==60U);
static_assert(sizeof(HandleRequest)==36U);
static_assert(sizeof(ReadRequest)==44U);
static_assert(sizeof(WriteRequest)==56U);
static_assert(sizeof(ListRequest)==60U);
static_assert(sizeof(ReplaceSharedRequest)==64U);
static_assert(sizeof(InfoPayload)==24U);
}
#endif

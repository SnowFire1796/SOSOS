#ifndef SOSOS_FILE_SERVICE_PROTOCOL_HPP
#define SOSOS_FILE_SERVICE_PROTOCOL_HPP
#include "sosos/service_protocol.hpp"
#include <stdint.h>
namespace sosos::service::filesystem {
inline constexpr uint32_t kPathBytes=24U;
inline constexpr uint32_t kReadChunkBytes=24U;
inline constexpr uint32_t kWriteChunkBytes=12U;
struct PathRequest { MessageHeader header;char path[kPathBytes]; };
struct CreateRequest { MessageHeader header;uint32_t type;char path[24U]; };
struct OpenRequest { MessageHeader header;uint32_t access;char path[24U]; };
struct HandleRequest { MessageHeader header;uint32_t handle; };
struct ReadRequest { MessageHeader header;uint32_t handle;uint32_t offset;uint32_t count; };
struct WriteRequest { MessageHeader header;uint32_t handle;uint32_t offset;uint32_t count;uint8_t bytes[kWriteChunkBytes]; };
struct ListRequest { MessageHeader header;char path[24U];uint32_t index; };
struct ReplaceSharedRequest { MessageHeader header;uint32_t bytes;char path[24U];uint64_t shared_handle; };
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
static_assert(sizeof(PathRequest)==44U);
static_assert(sizeof(CreateRequest)==48U);
static_assert(sizeof(OpenRequest)==48U);
static_assert(sizeof(HandleRequest)==24U);
static_assert(sizeof(ReadRequest)==32U);
static_assert(sizeof(WriteRequest)==44U);
static_assert(sizeof(ListRequest)==48U);
static_assert(sizeof(ReplaceSharedRequest)==56U);
static_assert(sizeof(InfoPayload)==24U);
}
#endif

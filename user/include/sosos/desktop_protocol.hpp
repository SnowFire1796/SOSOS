#ifndef SOSOS_DESKTOP_PROTOCOL_HPP
#define SOSOS_DESKTOP_PROTOCOL_HPP
#include <stdint.h>
#include "sosos/service_protocol.hpp"
namespace sosos::desktop {
inline constexpr uint32_t kProtocolVersion=1U;
inline constexpr uint32_t kMaxClients=32U;
inline constexpr uint32_t kSurfaceStrideBytes=16U*1024U*1024U;
inline constexpr uint64_t kClientSurfaceBase=64ULL*1024ULL*1024ULL*1024ULL+128ULL*1024ULL*1024ULL;
inline constexpr uint64_t kClientSurfaceRegionBytes=static_cast<uint64_t>(kMaxClients)*kSurfaceStrideBytes;
inline constexpr uint64_t kFontCacheBase=kClientSurfaceBase+kClientSurfaceRegionBytes;
enum class DisplayOperation:uint16_t { Reserve=48U,Attach=49U,Detach=50U,Damage=51U,Move=52U,Cancel=53U,Raise=54U };
enum class InputOperation:uint16_t { Register=64U,Unregister=65U };
enum class AuthorityOperation:uint16_t { Bind=96U };
struct WindowManagerBind {
 service::MessageHeader header;
 uint32_t manager_pid;
 uint32_t session_generation;
 uint64_t session_id;
 uint32_t init_pid;
 uint32_t reserved;
};
constexpr bool valid_window_manager_bind(const WindowManagerBind& bind,
                                         uint16_t service_id,
                                         uint32_t init_pid,
                                         uint32_t sender_pid) noexcept {
 return sender_pid==init_pid&&bind.header.version==service::kProtocolVersion&&
        bind.header.service==service_id&&
        bind.header.operation==static_cast<uint16_t>(AuthorityOperation::Bind)&&
        bind.header.request_id==1U&&
        bind.header.payload_bytes==sizeof(WindowManagerBind)-sizeof(service::MessageHeader)&&
        bind.header.status==0&&bind.manager_pid>1U&&bind.manager_pid!=init_pid&&
        bind.session_generation!=0U&&bind.session_id!=0U&&
        bind.init_pid==init_pid&&bind.reserved==0U;
}
struct DisplayReserve {
 service::MessageHeader header;uint64_t response_endpoint;
 uint32_t width,height,stride;int32_t x,y;uint32_t z_order;
};
struct DisplayAttach {
 service::MessageHeader header;uint64_t response_endpoint;
 uint32_t slot,width,height,stride;uint64_t shared_handle,mapping_base;
};
struct DisplayControl {
 service::MessageHeader header;uint64_t response_endpoint;
 uint32_t slot;int32_t x,y;uint32_t z_order;
};
struct DisplayReply {
 service::MessageHeader header;int32_t status;uint32_t slot;uint64_t mapping_base;
};
struct InputRegister {
 service::MessageHeader header;uint64_t response_endpoint,event_endpoint;
 int32_t x,y;uint32_t width,height,z_order;
};
struct InputUnregister {
 service::MessageHeader header;uint64_t response_endpoint;
};
struct InputReply { service::MessageHeader header;int32_t status;uint32_t client_id; };
struct LoginSecret {
 uint32_t magic;uint32_t version;uint32_t password_bytes;uint32_t reserved;
 char username[32];uint8_t password[128];
};
struct LoginSubmitPayload { uint32_t shared_handle_low,shared_handle_high;uint32_t response_endpoint_low,response_endpoint_high; };
struct SessionControlPayload { uint32_t response_endpoint_low,response_endpoint_high; };
struct LoginResult { service::MessageHeader header;int32_t status;uint32_t reserved; };
inline constexpr uint32_t kLoginSecretMagic=0x534F534CU;
inline constexpr uint32_t kLoginSecretVersion=1U;
inline constexpr uint32_t kLoginResultInitialAdministrator=1U;

constexpr bool valid_header(const service::MessageHeader& h,uint16_t service_id,
                            uint16_t operation,uint32_t payload_bytes) noexcept {
 return h.version==service::kProtocolVersion&&h.service==service_id&&
        h.operation==operation&&h.payload_bytes==payload_bytes;
}
constexpr uint64_t surface_base(uint32_t slot) noexcept {
 return slot<kMaxClients?kClientSurfaceBase+static_cast<uint64_t>(slot)*kSurfaceStrideBytes:0U;
}
static_assert(kFontCacheBase>=kClientSurfaceBase+kClientSurfaceRegionBytes);
static_assert((kFontCacheBase&4095ULL)==0U);
static_assert(sizeof(WindowManagerBind)<=64U);
static_assert(sizeof(DisplayReserve)<=64U);
static_assert(sizeof(DisplayAttach)<=64U);
static_assert(sizeof(DisplayControl)<=64U);
static_assert(sizeof(DisplayReply)<=64U);
static_assert(sizeof(InputRegister)<=64U);
static_assert(sizeof(InputReply)<=64U);
static_assert(sizeof(LoginSubmitPayload)==16U);
static_assert(sizeof(SessionControlPayload)==8U);
static_assert(sizeof(LoginResult)==28U);
}
#endif

#ifndef SOSOS_FONT_SERVICE_PROTOCOL_HPP
#define SOSOS_FONT_SERVICE_PROTOCOL_HPP
#include "sosos/service_protocol.hpp"
#include <stdint.h>
namespace sosos::font {
inline constexpr uint16_t kServiceId=static_cast<uint16_t>(service::Service::Font);
enum class Operation:uint16_t { Lookup=80U, Release=81U };
struct LookupRequest { service::MessageHeader header;uint64_t response_endpoint;uint32_t codepoint;uint32_t reserved; };
struct RequestIdSequence {
 uint32_t next;
 constexpr uint32_t take() noexcept {
  uint32_t value=next;if(value==0U)value=1U;
  next=value+1U;if(next==0U)next=1U;
  return value;
 }
};
constexpr bool cache_entry_can_serve(uint32_t owner_pid,uint32_t requester_pid,
                                     uint16_t references) noexcept {
 return references==0U||owner_pid==requester_pid;
}
// A release is a lease token: sender, request ID, and cache slot must all
// match so a duplicate release cannot drop another outstanding reference.
template<uint32_t Capacity>
struct LeaseTable {
 struct Entry { uint32_t owner_pid,request_id;uint16_t slot;bool used; };
 Entry entries[Capacity]{};
 // Atomically forget every outstanding lease held by a process that has exited.
 // The caller receives one slot per lease so it can decrement the cache reference
 // count once for each independently acquired token.
 constexpr bool release_owner(uint32_t owner_pid,uint16_t* slots,uint32_t capacity,
                              uint32_t* released) noexcept {
  if(owner_pid==0U||released==nullptr)return false;
  uint32_t required=0U;
  for(const auto& entry:entries)if(entry.used&&entry.owner_pid==owner_pid)++required;
  if(required>capacity||(required!=0U&&slots==nullptr))return false;
  uint32_t count=0U;
  for(auto& entry:entries)if(entry.used&&entry.owner_pid==owner_pid){
   slots[count++]=entry.slot;entry={};
  }
  *released=count;return true;
 }
 constexpr bool acquire(uint32_t owner_pid,uint32_t request_id,uint16_t slot) noexcept {
  if(owner_pid==0U||request_id==0U||slot>=32U)return false;
  for(const auto& entry:entries)
   if(entry.used&&entry.owner_pid==owner_pid&&entry.request_id==request_id)return false;
  for(auto& entry:entries)if(!entry.used){entry={owner_pid,request_id,slot,true};return true;}
  return false;
 }
 constexpr bool release(uint32_t owner_pid,uint32_t request_id,uint16_t slot) noexcept {
  if(owner_pid==0U||request_id==0U||slot>=32U)return false;
  for(auto& entry:entries)if(entry.used&&entry.owner_pid==owner_pid&&
      entry.request_id==request_id&&entry.slot==slot){entry={};return true;}
  return false;
 }
};
struct GlyphReply {
 service::MessageHeader header;uint32_t codepoint;uint64_t shared_handle;uint32_t bitmap_offset;
 uint16_t width,height,stride,advance;int16_t x_offset,y_offset;uint16_t slot,reserved;
};
inline bool valid_lookup(const LookupRequest& r) noexcept {
 return r.header.version==service::kProtocolVersion&&r.header.service==kServiceId&&
  r.header.operation==static_cast<uint16_t>(Operation::Lookup)&&r.header.request_id!=0U&&
  r.header.payload_bytes==sizeof(LookupRequest)-sizeof(service::MessageHeader)&&r.header.status==0&&
  r.response_endpoint!=0U&&r.reserved==0U&&r.codepoint<=0x10FFFFU&&
  !(r.codepoint>=0xD800U&&r.codepoint<=0xDFFFU);
}
inline bool valid_release(const LookupRequest& r) noexcept {
 return r.header.version==service::kProtocolVersion&&r.header.service==kServiceId&&
  r.header.operation==static_cast<uint16_t>(Operation::Release)&&r.header.request_id!=0U&&
  r.header.payload_bytes==sizeof(LookupRequest)-sizeof(service::MessageHeader)&&r.header.status==0&&
  r.response_endpoint==0U&&r.reserved==0U&&r.codepoint<32U;
}
static_assert(sizeof(LookupRequest)==40U);static_assert(sizeof(GlyphReply)==56U);
}
#endif

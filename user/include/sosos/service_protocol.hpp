#ifndef SOSOS_SERVICE_PROTOCOL_HPP
#define SOSOS_SERVICE_PROTOCOL_HPP
#include <stdint.h>
namespace sosos::service {
inline constexpr uint32_t kProtocolVersion=1U;
enum class Service:uint16_t { Init=1U,ProcessManager=2U,FileSystem=3U,BlockDevice=4U,Console=5U,Shell=6U,Log=7U };
enum class Operation:uint16_t { Hello=1U,Register=2U,Heartbeat=3U,Shutdown=4U,Open=16U,Close=17U,Read=18U,Write=19U,List=20U,Create=21U,Remove=22U,Spawn=32U,Wait=33U,Reap=34U };
struct MessageHeader { uint32_t version;uint16_t service;uint16_t operation;uint32_t request_id;uint32_t payload_bytes;int32_t status; };
inline constexpr uint32_t kMaxPayload=64U-sizeof(MessageHeader);
constexpr bool known_operation(uint16_t operation) noexcept {\n switch(static_cast<Operation>(operation)){\n case Operation::Hello:case Operation::Register:case Operation::Heartbeat:case Operation::Shutdown:\n case Operation::Open:case Operation::Close:case Operation::Read:case Operation::Write:\n case Operation::List:case Operation::Create:case Operation::Remove:case Operation::Spawn:\n case Operation::Wait:case Operation::Reap:return true;\n default:return false;\n }\n}\nconstexpr bool valid(const MessageHeader& h) noexcept {
 return h.version==kProtocolVersion&&h.service>=1U&&h.service<=7U&&
        known_operation(h.operation)&&h.payload_bytes<=kMaxPayload;
}
}
#endif

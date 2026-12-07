#ifndef SOSOS_SERVICE_PROTOCOL_HPP
#define SOSOS_SERVICE_PROTOCOL_HPP
#include <stdint.h>
namespace sosos::service {
inline constexpr uint32_t kProtocolVersion=1U;
enum class Service:uint16_t {
 Init=1U,ProcessManager=2U,FileSystem=3U,BlockDevice=4U,Console=5U,
 Shell=6U,Log=7U,Input=8U,Display=9U,Font=10U,WindowManager=11U
};
enum class Operation:uint16_t {
 Hello=1U,Register=2U,Heartbeat=3U,Shutdown=4U,
 Open=16U,Close=17U,Read=18U,Write=19U,List=20U,Create=21U,
 Remove=22U,Stat=23U,ReplaceShared=24U,
 Spawn=32U,Wait=33U,Reap=34U,CrashTest=35U,LoginSubmit=36U,
 LoginResult=37U,AccountCreate=38U,AccountCreateResult=39U,
 SessionLock=40U,SessionLogout=41U,SessionResult=42U,
 WindowCreate=80U,WindowDestroy=81U,WindowFocus=82U,WindowMove=83U,
 WindowResize=84U,WindowMinimize=85U,WindowMaximize=86U,
 WindowRestore=87U,WindowSetTitle=88U,WindowSetVisible=89U,
 WindowCloseReply=90U,WindowDamage=91U,WindowManagerBind=96U
};
struct MessageHeader {
 uint32_t version;uint16_t service;uint16_t operation;
 uint32_t request_id;uint32_t payload_bytes;int32_t status;
};
inline constexpr uint32_t kMaxPayload=64U-sizeof(MessageHeader);
constexpr bool known_operation(uint16_t operation) noexcept {
 switch(static_cast<Operation>(operation)) {
 case Operation::Hello:case Operation::Register:case Operation::Heartbeat:
 case Operation::Shutdown:case Operation::Open:case Operation::Close:
 case Operation::Read:case Operation::Write:case Operation::List:
 case Operation::Create:case Operation::Remove:case Operation::Stat:
 case Operation::ReplaceShared:case Operation::Spawn:case Operation::Wait:
 case Operation::Reap:case Operation::CrashTest:case Operation::LoginSubmit:
 case Operation::LoginResult:case Operation::AccountCreate:
 case Operation::AccountCreateResult:case Operation::SessionLock:
 case Operation::SessionLogout:case Operation::SessionResult:
 case Operation::WindowCreate:case Operation::WindowDestroy:
 case Operation::WindowFocus:case Operation::WindowMove:
 case Operation::WindowResize:case Operation::WindowMinimize:
 case Operation::WindowMaximize:case Operation::WindowRestore:
 case Operation::WindowSetTitle:case Operation::WindowSetVisible:
 case Operation::WindowCloseReply:case Operation::WindowDamage:case Operation::WindowManagerBind:
  return true;
 default:return false;
 }
}
constexpr bool valid(const MessageHeader& h) noexcept {
 return h.version==kProtocolVersion&&h.service>=1U&&h.service<=11U&&
        known_operation(h.operation)&&h.payload_bytes<=kMaxPayload;
}
}
#endif

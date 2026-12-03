#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/keyboard_scancode.hpp"
#include "sosos/input_protocol.hpp"
#include "sosos/input_router.hpp"
#include <stdint.h>
namespace {
uint64_t parse_handle(const char* text) noexcept {
 if(text==nullptr||text[0]=='\0')return 0U;
 uint64_t value=0U;
 for(uint32_t i=0U;text[i]!='\0';++i){
  if(text[i]<'0'||text[i]>'9')return 0U;
  const uint64_t digit=static_cast<uint64_t>(text[i]-'0');
  if(value>(UINT64_MAX-digit)/10U)return 0U;
  value=value*10U+digit;
 }
 return value;
}
void diagnostic(const char* text) noexcept {
 uint32_t size=0U;while(text[size]!='\0')++size;
 (void)sosos::user::console_write(text,size);
}
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc<5U)return 20;
 const uint64_t manager=parse_handle(argv[1]);
 const uint64_t events=parse_handle(argv[2]);
 const uint64_t console_pid_value=parse_handle(argv[4]);
 if(manager==0U||events==0U||console_pid_value==0U||console_pid_value>UINT32_MAX)return 21;
 const uint32_t console_pid=static_cast<uint32_t>(console_pid_value);
 sosos::input::Router<1U> router(800U,600U);
 if(!router.register_client(console_pid,{0,0,800U,600U},1U)||!router.focus(console_pid))return 26;
 const sosos::service::MessageHeader hello{sosos::service::kProtocolVersion,
  static_cast<uint16_t>(sosos::service::Service::Input),
  static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
 bool registered=false;
 for(uint32_t attempt=0U;attempt<100000U;++attempt){
  if(sosos::user::ipc_send(manager,&hello,static_cast<uint32_t>(sizeof(hello))).ok()){registered=true;break;}
  (void)sosos::user::yield();
 }
 if(!registered)return 22;
 diagnostic("SOSOS: PASS: Ring 3 input service started with delegated keyboard capability\n");
 sosos::input::Set1Decoder decoder;
 bool mouse_report_logged=false;
 for(;;){
  uint8_t scan_codes[16U]{};
  const auto read=sosos::user::keyboard_read(scan_codes,static_cast<uint32_t>(sizeof(scan_codes)));
  if(!read.ok())return 23;
  for(uint32_t i=0U;i<static_cast<uint32_t>(read.value);++i){
   const char character=decoder.feed(scan_codes[i]);
   if(character=='\0')continue;
   sosos::input::InputEvent event{sosos::input::kEventVersion,
    sosos::input::EventType::Key,static_cast<uint8_t>(character),0U,0U,0,0};
   sosos::input::RoutedEvent routed{};
   if(!router.route(event,&routed)||routed.target_pid!=console_pid)return 27;
   bool sent=false;
   for(uint32_t retry=0U;retry<1000U;++retry){
    if(sosos::user::ipc_send(events,&routed.event,static_cast<uint32_t>(sizeof(routed.event))).ok()){sent=true;break;}
    (void)sosos::user::yield();
   }
   if(!sent)return 24;
   (void)sosos::user::yield();
  }
  sosos::user_abi::MouseReport mouse{};
  const auto mouse_result=sosos::user::mouse_read(&mouse);
  if(mouse_result.ok()&&mouse_result.value==1){
   if(!mouse_report_logged){diagnostic("SOSOS: PASS: Ring 3 input service forwarded USB mouse report\n");mouse_report_logged=true;}
   const sosos::input::InputEvent event{sosos::input::kEventVersion,
    sosos::input::EventType::Mouse,0U,mouse.buttons,0U,
    static_cast<int16_t>(mouse.delta_x),static_cast<int16_t>(mouse.delta_y)};
   sosos::input::RoutedEvent routed{};
   if(!router.route(event,&routed)||routed.target_pid!=console_pid)continue;
   bool sent=false;
   for(uint32_t retry=0U;retry<1000U;++retry){
    if(sosos::user::ipc_send(events,&routed.event,static_cast<uint32_t>(sizeof(routed.event))).ok()){sent=true;break;}
    (void)sosos::user::yield();
   }
   if(!sent)return 25;
   (void)sosos::user::yield();
  }
  if(read.value==0&&(!mouse_result.ok()||mouse_result.value==0))(void)sosos::user::yield();
 }
}

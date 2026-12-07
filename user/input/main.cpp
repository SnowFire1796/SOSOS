#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/desktop_protocol.hpp"
#include "sosos/keyboard_scancode.hpp"
#include "sosos/input_protocol.hpp"
#include "sosos/input_router.hpp"
#include "sosos/service_stacking.hpp"
#include <stdint.h>
namespace {
struct ClientEndpoint { uint32_t client_id;uint64_t endpoint;bool active; };
uint64_t parse_handle(const char* text) noexcept {
 if(text==nullptr||text[0]=='\0')return 0U;uint64_t value=0U;
 for(uint32_t i=0U;text[i]!='\0';++i){if(text[i]<'0'||text[i]>'9')return 0U;
  const uint64_t digit=static_cast<uint64_t>(text[i]-'0');
  if(value>(UINT64_MAX-digit)/10U)return 0U;value=value*10U+digit;}
 return value;
}
void diagnostic(const char* text) noexcept {
 uint32_t size=0U;while(text[size]!='\0')++size;(void)sosos::user::console_write(text,size);
}
ClientEndpoint* find_endpoint(ClientEndpoint* clients,uint32_t capacity,uint32_t pid) noexcept {
 for(uint32_t i=0U;i<capacity;++i)if(clients[i].active&&clients[i].client_id==pid)return &clients[i];
 return nullptr;
}
bool send_reply(uint64_t endpoint,uint16_t operation,uint32_t request_id,int32_t status,uint32_t client_id) noexcept {
 const sosos::desktop::InputReply response{
  {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Input),
   operation,request_id,static_cast<uint32_t>(sizeof(sosos::desktop::InputReply)-sizeof(sosos::service::MessageHeader)),status},
  status,client_id};
 return endpoint!=0U&&sosos::user::ipc_send(endpoint,&response,static_cast<uint32_t>(sizeof(response))).ok();
}
void handle_control(uint64_t control,sosos::input::Router<sosos::desktop::kMaxClients>& router,
                    ClientEndpoint* clients,uint32_t capacity,
                    sosos::service::StackingOrder<sosos::desktop::kMaxClients>& stacking,
                    uint32_t authority_pid) noexcept {
 alignas(8) uint8_t packet[64U]{};uint32_t sender=0U;
 const auto received=sosos::user::ipc_receive_from(control,packet,static_cast<uint32_t>(sizeof(packet)),&sender,0U);
 if(!received.ok()||sender!=authority_pid||
    received.value<static_cast<int64_t>(sizeof(sosos::service::MessageHeader)))return;
 const auto* header=reinterpret_cast<const sosos::service::MessageHeader*>(packet);
 if(header->version!=sosos::service::kProtocolVersion||
    header->service!=static_cast<uint16_t>(sosos::service::Service::Input)||header->status!=0||header->request_id==0U||
    static_cast<uint64_t>(header->payload_bytes)+sizeof(*header)!=static_cast<uint64_t>(received.value))return;
 if(header->operation==static_cast<uint16_t>(sosos::desktop::InputOperation::Register)&&
    received.value==static_cast<int64_t>(sizeof(sosos::desktop::InputRegister))){
  sosos::desktop::InputRegister request{};for(uint32_t i=0U;i<sizeof(request);++i)reinterpret_cast<uint8_t*>(&request)[i]=packet[i];
  uint32_t slot=0U;while(slot<capacity&&clients[slot].active)++slot;
  const bool valid=sender!=0U&&sender!=1U&&request.response_endpoint!=0U&&request.event_endpoint!=0U&&
   request.width!=0U&&request.height!=0U&&slot<capacity&&find_endpoint(clients,capacity,sender)==nullptr;
  uint32_t service_z_order=0U;
  const bool ordered=valid&&stacking.acquire(sender,&service_z_order);
  // Never trust a client-supplied z-order: stacking priority is assigned by
  // the Input Service in registration order.
  const bool registered=ordered&&router.register_client(sender,
   {request.x,request.y,request.width,request.height},service_z_order);
  if(registered)clients[slot]={sender,request.event_endpoint,true};
  else if(ordered)(void)stacking.release(sender);
  const bool acknowledged=send_reply(request.response_endpoint,header->operation,header->request_id,registered?0:-1,sender);
  if(registered&&!acknowledged){(void)router.unregister_client(sender);(void)stacking.release(sender);clients[slot]={};}
  return;
 }
 if(header->operation==static_cast<uint16_t>(sosos::desktop::InputOperation::Unregister)&&
    received.value==static_cast<int64_t>(sizeof(sosos::desktop::InputUnregister))){
  sosos::desktop::InputUnregister request{};for(uint32_t i=0U;i<sizeof(request);++i)reinterpret_cast<uint8_t*>(&request)[i]=packet[i];
  ClientEndpoint* client=find_endpoint(clients,capacity,sender);
  const bool removed=client!=nullptr&&router.unregister_client(sender);
  if(removed){(void)stacking.release(sender);*client={};}
  (void)send_reply(request.response_endpoint,header->operation,header->request_id,removed?0:-1,sender);
 }
}
bool dispatch_event(const sosos::input::RoutedEvent& routed,uint64_t console_endpoint,
                    ClientEndpoint* clients,uint32_t capacity,
                    sosos::input::Router<sosos::desktop::kMaxClients>& router,
                    sosos::service::StackingOrder<sosos::desktop::kMaxClients>& stacking) noexcept {
 if(routed.target_client==1U)
  return sosos::user::ipc_send(console_endpoint,&routed.event,
    static_cast<uint32_t>(sizeof(routed.event))).ok();
 ClientEndpoint* client=find_endpoint(clients,capacity,routed.target_client);
 if(client==nullptr)return false;
 if(sosos::user::ipc_send(client->endpoint,&routed,static_cast<uint32_t>(sizeof(routed))).ok())return true;
 (void)router.unregister_client(routed.target_client);(void)stacking.release(routed.target_client);*client={};return false;
}
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc<6U)return 20;
 const uint64_t manager=parse_handle(argv[1]),console_events=parse_handle(argv[2]),control=parse_handle(argv[3]);
 const uint64_t bind_endpoint=parse_handle(argv[4]);
 const uint32_t init_pid=static_cast<uint32_t>(parse_handle(argv[5]));
 if(manager==0U||console_events==0U||control==0U||bind_endpoint==0U||init_pid==0U)return 21;
 sosos::user_abi::DisplayInfo display{};
 if(!sosos::user::display_info(&display).ok()||display.width==0U||display.height==0U)return 22;
 sosos::input::Router<sosos::desktop::kMaxClients> router(display.width,display.height);
 constexpr uint32_t kConsoleClient=1U;
 if(!router.register_client(kConsoleClient,{0,0,display.width,display.height},1U)||
    !router.focus(kConsoleClient))return 23;
 ClientEndpoint clients[sosos::desktop::kMaxClients]{};
 sosos::service::StackingOrder<sosos::desktop::kMaxClients> stacking;
 // Reserve the bottom stacking layer for the built-in console surface. Every
 // dynamically registered application is assigned a strictly higher order.
 uint32_t console_z_order=0U;
 if(!stacking.acquire(kConsoleClient,&console_z_order)||console_z_order!=1U)return 23;
 const auto hello=sosos::service::MessageHeader{sosos::service::kProtocolVersion,
  static_cast<uint16_t>(sosos::service::Service::Input),
  static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
 bool registered=false;
 for(uint32_t attempt=0U;attempt<100000U;++attempt){
  if(sosos::user::ipc_send(manager,&hello,static_cast<uint32_t>(sizeof(hello))).ok()){registered=true;break;}
  (void)sosos::user::yield();
 }
 if(!registered)return 24;
 sosos::desktop::WindowManagerBind binding{};uint32_t binder_pid=0U;
 const auto bind_received=sosos::user::ipc_receive_from(bind_endpoint,&binding,
  static_cast<uint32_t>(sizeof(binding)),&binder_pid);
 if(!bind_received.ok()||bind_received.value!=static_cast<int64_t>(sizeof(binding))||
    !sosos::desktop::valid_window_manager_bind(binding,
     static_cast<uint16_t>(sosos::service::Service::Input),init_pid,binder_pid))return 26;
 const uint32_t window_manager_pid=binding.manager_pid;
 diagnostic("SOSOS: PASS: Input authenticated exclusive Window Manager capability from Init\n");
 diagnostic("SOSOS: PASS: Ring 3 input service started with dynamic client registration and focus routing\n");
 sosos::input::Set1Decoder decoder;
 bool mouse_report_logged=false;
 bool dynamic_focus_logged=false;
 for(;;){
  handle_control(control,router,clients,sosos::desktop::kMaxClients,stacking,
                 window_manager_pid);
  uint8_t scan_codes[16U]{};
  const auto read=sosos::user::keyboard_read(scan_codes,static_cast<uint32_t>(sizeof(scan_codes)));
  if(!read.ok())return 25;
  for(uint32_t i=0U;i<static_cast<uint32_t>(read.value);++i){
   const char character=decoder.feed(scan_codes[i]);if(character=='\0')continue;
   if(character=='\n')diagnostic("SOSOS: PASS: Input Service decoded and forwarded Enter\n");
   const sosos::input::InputEvent event{sosos::input::kEventVersion,sosos::input::EventType::Key,
    static_cast<uint8_t>(character),0U,0U,0,0};
   sosos::input::RoutedEvent routed{};
   if(router.route(event,&routed))(void)dispatch_event(routed,console_events,clients,sosos::desktop::kMaxClients,router,stacking);
   (void)sosos::user::yield();
  }
  sosos::user_abi::MouseReport mouse{};
  const auto mouse_result=sosos::user::mouse_read(&mouse);
  if(mouse_result.ok()&&mouse_result.value==1){
   if(!mouse_report_logged){diagnostic("SOSOS: PASS: Ring 3 input service forwarded USB mouse report\n");mouse_report_logged=true;}
   // USB HID mouse Y is upward-positive; the display router uses downward-positive screen coordinates.
   const sosos::input::InputEvent event{sosos::input::kEventVersion,sosos::input::EventType::Mouse,
    0U,mouse.buttons,0U,static_cast<int16_t>(mouse.delta_x),
    sosos::input::usb_mouse_y_to_screen_delta(mouse.delta_y)};
   sosos::input::RoutedEvent routed{};
   if(router.route(event,&routed)){
    if(!dynamic_focus_logged&&router.focused()!=kConsoleClient){
     diagnostic("SOSOS: PASS: Input Service focused the dynamic Ring 3 client\n");
     dynamic_focus_logged=true;
    }
    if(mouse.buttons!=0U&&router.focused()==kConsoleClient)
     diagnostic("SOSOS: DEBUG: USB mouse button arrived without changing focus\n");
    (void)dispatch_event(routed,console_events,clients,sosos::desktop::kMaxClients,router,stacking);
   }
   (void)sosos::user::yield();
  }
  if(read.value==0&&(!mouse_result.ok()||mouse_result.value==0))(void)sosos::user::yield();
 }
}

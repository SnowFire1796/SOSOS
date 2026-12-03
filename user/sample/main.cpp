#include "sosos/runtime.hpp"
#include "sosos/desktop_protocol.hpp"
#include "sosos/software_renderer.hpp"
#include "sosos/input_protocol.hpp"
#include "sosos/input_router.hpp"
#include "sosos/vmm_paging.hpp"
#include <stdint.h>
namespace {
bool equal_text(const char* left,const char* right) noexcept {
 if(left==nullptr||right==nullptr)return false;uint32_t i=0U;
 while(left[i]!='\0'&&left[i]==right[i])++i;return left[i]==right[i];
}
uint64_t parse_decimal(const char* text) noexcept {
 if(text==nullptr||text[0]=='\0')return 0U;uint64_t value=0U;
 for(uint32_t i=0U;text[i]!='\0';++i){if(text[i]<'0'||text[i]>'9')return 0U;
  const uint64_t digit=static_cast<uint64_t>(text[i]-'0');
  if(value>(UINT64_MAX-digit)/10U)return 0U;value=value*10U+digit;}
 return value;
}
void diagnostic(const char* text) noexcept {
 uint32_t length=0U;while(text[length]!='\0')++length;(void)sosos::user::console_write(text,length);
}
bool receive_display_reply(uint64_t endpoint,uint32_t request_id,sosos::desktop::DisplayReply* output) noexcept {
 for(uint32_t attempt=0U;attempt<100000U;++attempt){
  sosos::desktop::DisplayReply reply{};
  const auto received=sosos::user::ipc_receive_timed(endpoint,&reply,static_cast<uint32_t>(sizeof(reply)),0U);
  if(received.ok()&&received.value==static_cast<int64_t>(sizeof(reply))&&
     reply.header.service==static_cast<uint16_t>(sosos::service::Service::Display)&&
     reply.header.request_id==request_id){*output=reply;return true;}
  (void)sosos::user::yield();
 }
 return false;
}
bool receive_input_reply(uint64_t endpoint,uint32_t request_id,sosos::desktop::InputReply* output) noexcept {
 for(uint32_t attempt=0U;attempt<100000U;++attempt){
  sosos::desktop::InputReply reply{};
  const auto received=sosos::user::ipc_receive_timed(endpoint,&reply,static_cast<uint32_t>(sizeof(reply)),0U);
  if(received.ok()&&received.value==static_cast<int64_t>(sizeof(reply))&&
     reply.header.service==static_cast<uint16_t>(sosos::service::Service::Input)&&
     reply.header.request_id==request_id){*output=reply;return true;}
  (void)sosos::user::yield();
 }
 return false;
}
int64_t desktop_client(uint64_t argc,const char* const* argv) noexcept {
 if(argc<6U)return 10;
 const uint32_t display_pid=static_cast<uint32_t>(parse_decimal(argv[1]));
 const uint32_t input_pid=static_cast<uint32_t>(parse_decimal(argv[2]));
 const uint64_t display_requests=parse_decimal(argv[3]),input_control=parse_decimal(argv[4]),manager=parse_decimal(argv[5]);
 if(display_pid==0U||input_pid==0U||display_requests==0U||input_control==0U||manager==0U)return 11;
 const auto self=sosos::user::process_self_id();
 if(!self.ok()||self.value<=0||self.value>UINT32_MAX)return 12;
 const uint32_t client_id=static_cast<uint32_t>(self.value);
 constexpr uint32_t width=240U,height=120U,stride=240U;
 constexpr int32_t x=96,y=92;
 constexpr uint64_t local_base=64ULL*1024ULL*1024ULL*1024ULL+96ULL*1024ULL*1024ULL;
 constexpr uint64_t permissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
 const auto response=sosos::user::endpoint_create();
 const auto events=sosos::user::endpoint_create();
 if(!response.ok()||!events.ok())return 13;
 const uint64_t response_endpoint=static_cast<uint64_t>(response.value);
 const uint64_t event_endpoint=static_cast<uint64_t>(events.value);
 if(!sosos::user::ipc_transfer(response_endpoint,display_pid,1U).ok()||
    !sosos::user::ipc_transfer(response_endpoint,input_pid,1U).ok()||
    !sosos::user::ipc_transfer(event_endpoint,input_pid,1U).ok())return 14;
 sosos::desktop::DisplayReserve reserve{
  {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Display),
   static_cast<uint16_t>(sosos::desktop::DisplayOperation::Reserve),1U,
   static_cast<uint32_t>(sizeof(sosos::desktop::DisplayReserve)-sizeof(sosos::service::MessageHeader)),0},
  response_endpoint,width,height,stride,x,y,20U};
 if(!sosos::user::ipc_send(display_requests,&reserve,static_cast<uint32_t>(sizeof(reserve))).ok())return 15;
 sosos::desktop::DisplayReply reserve_reply{};
 if(!receive_display_reply(response_endpoint,1U,&reserve_reply)||reserve_reply.status!=0||
    reserve_reply.slot>=sosos::desktop::kMaxClients||reserve_reply.mapping_base==0U)return 16;
 const uint32_t pages=static_cast<uint32_t>((static_cast<uint64_t>(stride)*height*4U+4095U)/4096U);
 const auto object=sosos::user::shared_create(pages);
 if(!object.ok()||object.value==0)return 17;
 const uint64_t shared_handle=static_cast<uint64_t>(object.value);
 if(!sosos::user::shared_map(shared_handle,0U,local_base,permissions).ok()){
  (void)sosos::user::shared_revoke(shared_handle);return 18;
 }
 if(sosos::user::shared_map(shared_handle,display_pid,reserve_reply.mapping_base,permissions).value!=-2||
    !sosos::user::shared_grant(shared_handle,display_pid).ok()){
  (void)sosos::user::shared_revoke(shared_handle);return 18;
 }
 auto* pixel=reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(local_base));
 sosos::render::Surface surface{pixel,static_cast<uint64_t>(pages)*1024ULL,width,height,stride};
 if(!sosos::render::fill_rect(surface,{0,0,width,height},0xFF27354BU)||
    !sosos::render::fill_rect(surface,{0,0,width,28U},0xFF405675U)||
    !sosos::render::fill_rect(surface,{0,0,4U,height},0xFF7497FFU)||
    !sosos::render::draw_text(surface,12,10,"SOSOS APPLICATION",0xFFFFFFFFU,1U)||
    !sosos::render::draw_text(surface,16,52,"CLICK TO FOCUS",0xFFEFF3FAU,1U)||
    !sosos::render::draw_text(surface,16,76,"PRESS Z TO TEST INPUT",0xFFB7C7E0U,1U)){
  (void)sosos::user::shared_revoke(shared_handle);return 19;
 }
 sosos::desktop::DisplayAttach attach{
  {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Display),
   static_cast<uint16_t>(sosos::desktop::DisplayOperation::Attach),2U,
   static_cast<uint32_t>(sizeof(sosos::desktop::DisplayAttach)-sizeof(sosos::service::MessageHeader)),0},
  response_endpoint,reserve_reply.slot,width,height,stride,shared_handle,reserve_reply.mapping_base};
 if(!sosos::user::ipc_send(display_requests,&attach,static_cast<uint32_t>(sizeof(attach))).ok())return 20;
 sosos::desktop::DisplayReply attach_reply{};
 if(!receive_display_reply(response_endpoint,2U,&attach_reply)||attach_reply.status!=0)return 21;
 sosos::desktop::InputRegister input{
  {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Input),
   static_cast<uint16_t>(sosos::desktop::InputOperation::Register),3U,
   static_cast<uint32_t>(sizeof(sosos::desktop::InputRegister)-sizeof(sosos::service::MessageHeader)),0},
  response_endpoint,event_endpoint,x,y,width,height,20U};
 if(!sosos::user::ipc_send(input_control,&input,static_cast<uint32_t>(sizeof(input))).ok())return 22;
 sosos::desktop::InputReply input_reply{};
 if(!receive_input_reply(response_endpoint,3U,&input_reply)||input_reply.status!=0||
    input_reply.client_id!=client_id)return 23;
 const sosos::service::MessageHeader hello{sosos::service::kProtocolVersion,
  static_cast<uint16_t>(sosos::service::Service::Shell),
  static_cast<uint16_t>(sosos::service::Operation::Hello),0xD35U,0U,0};
 if(!sosos::user::ipc_send(manager,&hello,static_cast<uint32_t>(sizeof(hello))).ok())return 24;
 diagnostic("SOSOS: PASS: dynamic application registered shared surface with Display and Input services\n");
 for(;;){
  sosos::input::RoutedEvent event{};
  const auto received=sosos::user::ipc_receive_timed(event_endpoint,&event,static_cast<uint32_t>(sizeof(event)),0U);
  if(received.ok()&&received.value==static_cast<int64_t>(sizeof(event))&&
     event.target_client==client_id&&sosos::input::valid(event.event)&&
     event.event.type==sosos::input::EventType::Key&&event.event.ascii=='z'){
   diagnostic("SOSOS: PASS: focused keyboard event routed to dynamic Ring 3 application\n");
  }
  if(received.ok()&&received.value==static_cast<int64_t>(sizeof(event))&&
     event.target_client==client_id&&sosos::input::valid(event.event)&&
     event.event.type==sosos::input::EventType::Key&&event.event.ascii=='q'){
   sosos::desktop::InputUnregister unregister{
    {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Input),
     static_cast<uint16_t>(sosos::desktop::InputOperation::Unregister),4U,
     static_cast<uint32_t>(sizeof(sosos::desktop::InputUnregister)-sizeof(sosos::service::MessageHeader)),0},
    response_endpoint};
   if(!sosos::user::ipc_send(input_control,&unregister,static_cast<uint32_t>(sizeof(unregister))).ok())return 25;
   sosos::desktop::InputReply input_ack{};
   if(!receive_input_reply(response_endpoint,4U,&input_ack)||input_ack.status!=0)return 26;
   sosos::desktop::DisplayControl detach{
    {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Display),
     static_cast<uint16_t>(sosos::desktop::DisplayOperation::Detach),5U,
     static_cast<uint32_t>(sizeof(sosos::desktop::DisplayControl)-sizeof(sosos::service::MessageHeader)),0},
    response_endpoint,reserve_reply.slot,0,0,0U};
   if(!sosos::user::ipc_send(display_requests,&detach,static_cast<uint32_t>(sizeof(detach))).ok())return 27;
   sosos::desktop::DisplayReply display_ack{};
   if(!receive_display_reply(response_endpoint,5U,&display_ack)||display_ack.status!=0)return 28;
   if(!sosos::user::shared_revoke(shared_handle).ok())return 29;
   diagnostic("SOSOS: PASS: dynamic client detached input/display surfaces and revoked shared memory\n");
   return 0;
  }
  (void)sosos::user::yield();
 }
}
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc==6U&&argv!=nullptr&&equal_text(argv[0],"desktop-client"))return desktop_client(argc,argv);
 if(argc==1U&&argv!=nullptr&&equal_text(argv[0],"display-denied")){
  sosos::user_abi::DisplayInfo info{};
  const auto query=sosos::user::display_info(&info);
  const auto grant=sosos::user::display_grant(0U);
  const auto present=sosos::user::display_present(nullptr,0U,0U,0U);
  return query.ok()&&grant.value==-2&&present.value==-2?0:4;
 }
 if(argc==3U&&argv!=nullptr&&equal_text(argv[0],"shared-test")){
  const uint64_t address=parse_decimal(argv[1]),handle=parse_decimal(argv[2]);
  if(address==0U||handle==0U)return 2;
  auto* shared=reinterpret_cast<volatile uint32_t*>(static_cast<uintptr_t>(address));
  shared[0]=0x534F534FU;shared[1]=0x4D323153U;
  if(sosos::user::shared_revoke(handle).value!=-2)return 3;
  return 0;
 }
 static constexpr char message[]="SOSOS: PASS: disk-loaded sample application executed\n";
 (void)sosos::user::console_write(message,static_cast<uint32_t>(sizeof(message)-1U));
 return 0;
}

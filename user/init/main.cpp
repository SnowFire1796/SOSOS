#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include <stdint.h>
extern "C" const uint8_t sosos_console_service_start[];
extern "C" const uint8_t sosos_console_service_end[];
static uint32_t append_decimal(char* output,uint64_t value) noexcept {
 char reverse[24];uint32_t count=0U;do{reverse[count++]=static_cast<char>('0'+(value%10U));value/=10U;}while(value!=0U&&count<24U);
 for(uint32_t i=0U;i<count;++i)output[i]=reverse[count-i-1U];output[count]='\0';return count;
}
extern "C" int64_t user_main(uint64_t,const char* const*,const char* const*) noexcept {
 const auto endpoint=sosos::user::endpoint_create();
 if(!endpoint.ok())return 10;
 const uintptr_t start=reinterpret_cast<uintptr_t>(sosos_console_service_start);
 const uintptr_t end=reinterpret_cast<uintptr_t>(sosos_console_service_end);
 if(end<=start||end-start>65536U)return 11;
 for(uint32_t attempt=0U;attempt<3U;++attempt){
  char endpoint_text[24];(void)append_decimal(endpoint_text,static_cast<uint64_t>(endpoint.value));
  const char* arguments[2]={"console",endpoint_text};
  const char* environment[1]={"SERVICE=console"};
  const auto child=sosos::user::spawn_sos(sosos_console_service_start,static_cast<uint32_t>(end-start),arguments,2U,environment,1U);
  if(!child.ok())continue;
  const auto child_id=sosos::user::process_id(static_cast<uint64_t>(child.value));
  if(!child_id.ok()||child_id.value<=0||child_id.value>UINT32_MAX){
   (void)sosos::user::wait_process(static_cast<uint64_t>(child.value));
   (void)sosos::user::reap_process(static_cast<uint64_t>(child.value));
   continue;
  }
  const auto delegated=sosos::user::ipc_transfer(static_cast<uint64_t>(endpoint.value),static_cast<uint32_t>(child_id.value),static_cast<uint8_t>(1U));
  alignas(sosos::service::MessageHeader) uint8_t message[64U]{};
  const auto received=delegated.ok()?sosos::user::syscall(10U,static_cast<uint64_t>(endpoint.value),reinterpret_cast<uint64_t>(message),sizeof(message),1000U):sosos::user::Result{-1};
  const bool hello=received.ok()&&received.value==static_cast<int64_t>(sizeof(sosos::service::MessageHeader))&&
   sosos::service::valid(*reinterpret_cast<const sosos::service::MessageHeader*>(message))&&
   reinterpret_cast<const sosos::service::MessageHeader*>(message)->service==static_cast<uint16_t>(sosos::service::Service::Console)&&
   reinterpret_cast<const sosos::service::MessageHeader*>(message)->operation==static_cast<uint16_t>(sosos::service::Operation::Hello);
  const auto waited=sosos::user::wait_process(static_cast<uint64_t>(child.value));
  const auto reaped=sosos::user::reap_process(static_cast<uint64_t>(child.value));
  if(hello&&waited.ok()&&waited.value==0&&reaped.ok()&&reaped.value==0)return 0;
 }
 return 19;
}

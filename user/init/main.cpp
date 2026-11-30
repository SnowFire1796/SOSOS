#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/service_registry.hpp"
#include <stdint.h>
extern "C" const uint8_t sosos_console_service_start[];
extern "C" const uint8_t sosos_console_service_end[];
namespace {
struct ConsoleInstance { int64_t handle;uint32_t pid; };
bool start_console(ConsoleInstance* instance,sosos::services::Registry* registry) noexcept {
 if(instance==nullptr||registry==nullptr)return false;
 const auto endpoint=sosos::user::endpoint_create();
 if(!endpoint.ok())return false;
 const uintptr_t start=reinterpret_cast<uintptr_t>(sosos_console_service_start);
 const uintptr_t end=reinterpret_cast<uintptr_t>(sosos_console_service_end);
 if(end<=start||end-start>65536U)return false;
 char endpoint_text[24];uint64_t value=static_cast<uint64_t>(endpoint.value);
 char reverse[24];uint32_t digits=0U;
 do{reverse[digits++]=static_cast<char>('0'+(value%10U));value/=10U;}while(value!=0U&&digits<24U);
 for(uint32_t i=0U;i<digits;++i)endpoint_text[i]=reverse[digits-i-1U];
 endpoint_text[digits]='\0';
 const char* arguments[2]={"console",endpoint_text};
 const char* environment[1]={"SERVICE=console"};
 const auto child=sosos::user::spawn_sos(sosos_console_service_start,static_cast<uint32_t>(end-start),arguments,2U,environment,1U);
 if(!child.ok())return false;
 const auto child_id=sosos::user::process_id(static_cast<uint64_t>(child.value));
 if(!child_id.ok()||child_id.value<=0||child_id.value>UINT32_MAX){
  (void)sosos::user::wait_process(static_cast<uint64_t>(child.value));
  (void)sosos::user::reap_process(static_cast<uint64_t>(child.value));
  return false;
 }
 if(!sosos::user::ipc_transfer(static_cast<uint64_t>(endpoint.value),static_cast<uint32_t>(child_id.value),1U).ok()){
  (void)sosos::user::wait_process(static_cast<uint64_t>(child.value));
  (void)sosos::user::reap_process(static_cast<uint64_t>(child.value));
  return false;
 }
 alignas(sosos::service::MessageHeader) uint8_t message[64U]{};
 const auto received=sosos::user::syscall(10U,static_cast<uint64_t>(endpoint.value),reinterpret_cast<uint64_t>(message),sizeof(message),1000U);
 const auto* header=reinterpret_cast<const sosos::service::MessageHeader*>(message);
 if(!received.ok()||received.value!=static_cast<int64_t>(sizeof(*header))||
    !sosos::service::valid(*header)||
    header->service!=static_cast<uint16_t>(sosos::service::Service::Console)||
    header->operation!=static_cast<uint16_t>(sosos::service::Operation::Hello)){
  (void)sosos::user::wait_process(static_cast<uint64_t>(child.value));
  (void)sosos::user::reap_process(static_cast<uint64_t>(child.value));
  return false;
 }
 const uint32_t pid=static_cast<uint32_t>(child_id.value);
 const uint16_t service_id=static_cast<uint16_t>(sosos::service::Service::Console);
 if(!registry->register_service(service_id,pid,static_cast<uint64_t>(endpoint.value))||
    !registry->set_state(service_id,pid,sosos::services::RegistryState::Running)){
  (void)sosos::user::wait_process(static_cast<uint64_t>(child.value));
  (void)sosos::user::reap_process(static_cast<uint64_t>(child.value));
  (void)registry->unregister_service(service_id,pid);
  return false;
 }
 instance->handle=child.value;instance->pid=pid;
 return true;
}
void write_status(const char* text) noexcept {
 uint32_t length=0U;while(text[length]!='\0')++length;
 (void)sosos::user::console_write(text,length);
}
}
extern "C" int64_t user_main(uint64_t,const char* const*,const char* const*) noexcept {
 ConsoleInstance console{};
 sosos::services::Registry registry{};
 uint32_t restart_count=0U;
 while(!start_console(&console,&registry)){
  if(++restart_count>=3U){write_status("SOSOS: FATAL: console service startup retry limit reached\n");for(;;)(void)sosos::user::yield();}
  for(uint32_t delay=0U;delay<100000U;++delay)(void)sosos::user::yield();
 }
 int64_t initial_exit_code=0;
 const auto initial_status=sosos::user::process_status(static_cast<uint64_t>(console.handle),&initial_exit_code);
 const auto denied_status=sosos::user::process_status(0U,&initial_exit_code);
 if(!initial_status.ok()||initial_status.value!=0||denied_status.value!=-2)return 31;
 write_status("SOSOS: PASS: parent-only ProcessStatus reports live child and denies foreign handles\n");
 write_status("SOSOS: PASS: Ring 3 system manager registered and started console service\n");
 write_status("SOSOS: BOOT TEST COMPLETE\n");
 for(;;){
  int64_t exit_code=0;
  const auto status=sosos::user::process_status(static_cast<uint64_t>(console.handle),&exit_code);
  if(!status.ok()){for(uint32_t delay=0U;delay<10000U;++delay)(void)sosos::user::yield();continue;}
  if(status.value==0){for(uint32_t delay=0U;delay<10000U;++delay)(void)sosos::user::yield();continue;}
  (void)registry.unregister_service(static_cast<uint16_t>(sosos::service::Service::Console),console.pid);
  (void)sosos::user::wait_process(static_cast<uint64_t>(console.handle));
  (void)sosos::user::reap_process(static_cast<uint64_t>(console.handle));
  if(restart_count>=3U){write_status("SOSOS: WARN: console service restart budget exhausted\n");for(;;)(void)sosos::user::yield();}
  ++restart_count;
  write_status("SOSOS: WARN: console service exited; restarting\n");
  while(!start_console(&console,&registry)){
   if(++restart_count>=3U){write_status("SOSOS: WARN: console restart budget exhausted\n");for(;;)(void)sosos::user::yield();}
   for(uint32_t delay=0U;delay<100000U;++delay)(void)sosos::user::yield();
  }
 }
}

#include "sosos/runtime.hpp"
#include <stdint.h>
extern "C" const uint8_t sosos_console_service_start[];
extern "C" const uint8_t sosos_console_service_end[];
extern "C" [[noreturn]] void _start() noexcept {
 const auto endpoint=sosos::user::endpoint_create();
 if(!endpoint.ok())sosos::user::exit(10);
 const char* arguments[1]={"console"};
 const char* environment[1]={"SERVICE=console"};
 const uintptr_t start=reinterpret_cast<uintptr_t>(sosos_console_service_start);
 const uintptr_t end=reinterpret_cast<uintptr_t>(sosos_console_service_end);
 if(end<=start||end-start>65536U)sosos::user::exit(11);
 const auto child=sosos::user::spawn_sos(sosos_console_service_start,static_cast<uint32_t>(end-start),arguments,1U,environment,1U);
 if(!child.ok())sosos::user::exit(12);
 const auto waited=sosos::user::wait_process(static_cast<uint64_t>(child.value));
 if(!waited.ok()||waited.value!=0)sosos::user::exit(13);
 const auto reaped=sosos::user::reap_process(static_cast<uint64_t>(child.value));
 if(!reaped.ok()||reaped.value!=0)sosos::user::exit(14);
 sosos::user::exit(0);
}

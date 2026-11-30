#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include <stdint.h>
static uint64_t parse_handle(const char* text) noexcept {
 if(text==nullptr||text[0]=='\0')return 0U;uint64_t value=0U;
 for(uint32_t i=0U;text[i]!='\0';++i){const char c=text[i];if(c<'0'||c>'9')return 0U;const uint64_t digit=static_cast<uint64_t>(c-'0');if(value>(UINT64_MAX-digit)/10U)return 0U;value=value*10U+digit;}
 return value;
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc<2U)return 20;
 const uint64_t endpoint=parse_handle(argv[1]);if(endpoint==0U)return 21;
 const sosos::service::MessageHeader hello{sosos::service::kProtocolVersion,
  static_cast<uint16_t>(sosos::service::Service::Console),
  static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
 const auto sent=sosos::user::ipc_send(endpoint,&hello,static_cast<uint32_t>(sizeof(hello)));
 if(!sent.ok())return 22;
 static constexpr char message[]="SOSOS: PASS: Ring 3 console service started\n";
 const auto written=sosos::user::console_write(message,static_cast<uint32_t>(sizeof(message)-1U));
 if(!written.ok())return 23;
 for(;;)(void)sosos::user::yield();
}

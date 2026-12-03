#include "sosos/runtime.hpp"
#include <stdint.h>
namespace {
uint64_t parse_decimal(const char* text) noexcept {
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
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc==3U&&argv!=nullptr&&argv[1]!=nullptr&&argv[2]!=nullptr&&
    argv[1][0]=='s'&&argv[1][1]=='h'&&argv[1][2]=='a'&&argv[1][3]=='r'&&
    argv[1][4]=='e'&&argv[1][5]=='d'&&argv[1][6]=='-'&&argv[1][7]=='t'&&
    argv[1][8]=='e'&&argv[1][9]=='s'&&argv[1][10]=='t'&&argv[1][11]=='\0'){
  const uint64_t address=parse_decimal(argv[2]);
  if(address==0U)return 2;
  auto* shared=reinterpret_cast<volatile uint32_t*>(static_cast<uintptr_t>(address));
  shared[0]=0x534F534FU;
  shared[1]=0x4D323153U;
  return 0;
 }
 static constexpr char message[]="SOSOS: PASS: disk-loaded sample application executed\n";
 (void)sosos::user::console_write(message,static_cast<uint32_t>(sizeof(message)-1U));
 return 0;
}

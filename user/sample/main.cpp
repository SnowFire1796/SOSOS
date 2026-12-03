#include "sosos/runtime.hpp"
#include <stdint.h>
namespace {
bool equal_text(const char* left,const char* right) noexcept {
 if(left==nullptr||right==nullptr)return false;
 uint32_t i=0U;while(left[i]!='\0'&&left[i]==right[i])++i;
 return left[i]==right[i];
}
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
 if(argc==1U&&argv!=nullptr&&equal_text(argv[0],"display-denied")){
  sosos::user_abi::DisplayInfo info{};
  const auto query=sosos::user::display_info(&info);
  const auto grant=sosos::user::display_grant(0U);
  const auto present=sosos::user::display_present(nullptr,0U,0U,0U);
  return query.value==-2&&grant.value==-2&&present.value==-2?0:4;
 }
 if(argc==3U&&argv!=nullptr&&equal_text(argv[0],"shared-test")){
  const uint64_t address=parse_decimal(argv[1]);
  const uint64_t handle=parse_decimal(argv[2]);
  if(address==0U||handle==0U)return 2;
  auto* shared=reinterpret_cast<volatile uint32_t*>(static_cast<uintptr_t>(address));
  shared[0]=0x534F534FU;
  shared[1]=0x4D323153U;
  // A mapped child may write its granted pages, but cannot revoke its parent's object.
  if(sosos::user::shared_revoke(handle).value!=-2)return 3;
  return 0;
 }
 static constexpr char message[]="SOSOS: PASS: disk-loaded sample application executed\n";
 (void)sosos::user::console_write(message,static_cast<uint32_t>(sizeof(message)-1U));
 return 0;
}

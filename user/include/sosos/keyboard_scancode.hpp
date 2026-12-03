#ifndef SOSOS_KEYBOARD_SCANCODE_HPP
#define SOSOS_KEYBOARD_SCANCODE_HPP
#include <stdint.h>
namespace sosos::input {
class Set1Decoder {
public:
 char feed(uint8_t code) noexcept {
  if(code==0xE0U){extended_=true;return '\0';}
  if(extended_){extended_=false;return code==0x1CU?'\n':'\0';}
  const bool released=(code&0x80U)!=0U;
  const uint8_t key=static_cast<uint8_t>(code&0x7FU);
  if(key==0x2AU){left_shift_=!released;return '\0';}
  if(key==0x36U){right_shift_=!released;return '\0';}
  if(key==0x3AU){if(!released)caps_lock_=!caps_lock_;return '\0';}
  if(released)return '\0';
  const bool shifted=left_shift_||right_shift_;
  char value='\0';
  switch(key){
  case 0x02U:value=shifted?'!':'1';break;case 0x03U:value=shifted?'@':'2';break;
  case 0x04U:value=shifted?'#':'3';break;case 0x05U:value=shifted?'$':'4';break;
  case 0x06U:value=shifted?'%':'5';break;case 0x07U:value=shifted?'^':'6';break;
  case 0x08U:value=shifted?'&':'7';break;case 0x09U:value=shifted?'*':'8';break;
  case 0x0AU:value=shifted?'(':'9';break;case 0x0BU:value=shifted?')':'0';break;
  case 0x0CU:value=shifted?'_':'-';break;case 0x0DU:value=shifted?'+':'=';break;
  case 0x0EU:value='\b';break;case 0x0FU:value='\t';break;
  case 0x10U:value='q';break;case 0x11U:value='w';break;case 0x12U:value='e';break;
  case 0x13U:value='r';break;case 0x14U:value='t';break;case 0x15U:value='y';break;
  case 0x16U:value='u';break;case 0x17U:value='i';break;case 0x18U:value='o';break;
  case 0x19U:value='p';break;case 0x1AU:value=shifted?'{':'[';break;
  case 0x1BU:value=shifted?'}':']';break;case 0x1CU:value='\n';break;
  case 0x1EU:value='a';break;case 0x1FU:value='s';break;case 0x20U:value='d';break;
  case 0x21U:value='f';break;case 0x22U:value='g';break;case 0x23U:value='h';break;
  case 0x24U:value='j';break;case 0x25U:value='k';break;case 0x26U:value='l';break;
  case 0x27U:value=shifted?':':';';break;case 0x28U:value=shifted?'"':'\'';break;
  case 0x29U:value=shifted?'~':'`';break;case 0x2BU:value=shifted?'|':'\\';break;
  case 0x2CU:value='z';break;case 0x2DU:value='x';break;case 0x2EU:value='c';break;
  case 0x2FU:value='v';break;case 0x30U:value='b';break;case 0x31U:value='n';break;
  case 0x32U:value='m';break;case 0x33U:value=shifted?'<':',';break;
  case 0x34U:value=shifted?'>':'.';break;case 0x35U:value=shifted?'?':'/';break;
  case 0x39U:value=' ';break;
  default:return '\0';
  }
  if(value>='a'&&value<='z'&&(caps_lock_!=shifted))
   value=static_cast<char>(value-'a'+'A');
  return value;
 }
private:
 bool left_shift_{false};
 bool right_shift_{false};
 bool caps_lock_{false};
 bool extended_{false};
};
}
#endif

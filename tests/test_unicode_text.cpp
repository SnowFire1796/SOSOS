#include "sosos/unicode_text.hpp"
#include <cstdlib>
#include <iostream>
int main(){using namespace sosos::text;
 const uint8_t ascii[]={'A'};const Decode a=decode_one(ascii,sizeof(ascii));
 if(!a.valid||a.codepoint!='A'||a.bytes!=1U)return 1;
 const uint8_t arabic[]={0xD8U,0xB3U};const Decode ar=decode_one(arabic,sizeof(arabic));
 if(!ar.valid||ar.codepoint!=0x0633U||ar.bytes!=2U)return 2;
 const uint8_t overlong[]={0xC0U,0xAFU};if(decode_one(overlong,sizeof(overlong)).valid)return 3;
 const uint8_t surrogate[]={0xEDU,0xA0U,0x80U};if(decode_one(surrogate,sizeof(surrogate)).valid)return 4;
 const uint8_t truncated[]={0xF0U,0x9FU};if(decode_one(truncated,sizeof(truncated)).valid)return 5;
 const uint32_t mixed[]={0x0633U,'A','B','1','2'};
 uint32_t order[5U]{};uint8_t levels[5U]{};
 if(!visual_order(mixed,5U,true,order,levels))return 6;
 if(order[0]!=1U||order[1]!=2U||order[2]!=3U||order[3]!=4U||order[4]!=0U)return 7;
 if(!combining(0x0651U)||direction('A')!=Direction::LeftToRight||
    direction(0x0633U)!=Direction::RightToLeft)return 8;
 const uint32_t beh_sin_beh[]={0x0628U,0x0633U,0x0628U};
 uint32_t shaped[8U]{};uint32_t shaped_count=0U;
 if(!shape_arabic(beh_sin_beh,3U,shaped,8U,&shaped_count)||shaped_count!=3U||
    shaped[0]!=0xFE91U||shaped[1]!=0xFEB4U||shaped[2]!=0xFE90U)return 9;
 const uint32_t lam_alef[]={0x0644U,0x0627U};
 if(!shape_arabic(lam_alef,2U,shaped,8U,&shaped_count)||shaped_count!=1U||shaped[0]!=0xFEFBU)return 10;
 const uint32_t lam_alef_joined[]={0x0628U,0x0644U,0x0627U};
 if(!shape_arabic(lam_alef_joined,3U,shaped,8U,&shaped_count)||shaped_count!=2U||
    shaped[0]!=0xFE91U||shaped[1]!=0xFEFCU)return 11;
 std::cout<<"PASS: UTF-8 decoding, Arabic contextual forms and lam-alef ligatures, and bounded BiDi runs\n";
 return EXIT_SUCCESS;
}

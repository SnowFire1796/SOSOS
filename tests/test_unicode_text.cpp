#include "sosos/unicode_text.hpp"
#include "unicode_grapheme_conformance.hpp"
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
 const uint32_t isolate_text[]={0x05D0U,0x2066U,'A','1',0x2069U,0x05D1U};
 uint32_t bidi_order[32U]{};uint8_t bidi_levels[32U]{};
 if(!visual_order_uax9(isolate_text,6U,true,bidi_order,bidi_levels)||
    (bidi_levels[2U]&1U)!=0U||(bidi_levels[5U]&1U)==0U)return 12;
 const uint32_t embedded_text[]={0x05D0U,0x202BU,'A','B',0x202CU,0x05D1U};
 if(!visual_order_uax9(embedded_text,6U,true,bidi_order,bidi_levels)||
    (bidi_levels[2U]&1U)!=0U||(bidi_levels[5U]&1U)==0U)return 13;
 if(mirrored_codepoint('(')!=')'||mirrored_codepoint(')')!='(')return 14;
 // Unicode 17 DerivedBidiClass coverage includes scripts outside the original
 // hand-maintained Latin/Hebrew/Arabic ranges and explicit format controls.
 const uint32_t yezidi_rtl[]={0x10E80U};
 const uint32_t latin_then_yezidi[]={'A',0x10E80U};
 if(!paragraph_rtl_uax9(yezidi_rtl,1U)||
    paragraph_rtl_uax9(latin_then_yezidi,2U))return 30;
 const uint32_t isolate_rtl_inside_ltr_outside[]={0x2066U,0x05D0U,0x2069U,'A'};
 const uint32_t isolate_ltr_inside_rtl_outside[]={0x2067U,'A',0x2069U,0x05D0U};
 if(paragraph_rtl_uax9(isolate_rtl_inside_ltr_outside,4U)||
    !paragraph_rtl_uax9(isolate_ltr_inside_rtl_outside,4U))return 37;
 if(bidi_class(0x10E80U)!=BidiClass::R||bidi_class(0x1EE00U)!=BidiClass::AL||
    bidi_class(0x0661U)!=BidiClass::AN||bidi_class(0x202AU)!=BidiClass::LRE||
    bidi_class(0x10FFFFU)!=BidiClass::BN)return 16;
 if(!bidi_format_control(0x202AU)||!bidi_format_control(0x2066U)||
    !bidi_format_control(0x00ADU)||bidi_format_control('A')||
    !default_ignorable(0x200EU)||!default_ignorable(0xFE0FU)||
    !default_ignorable(0x200DU)||default_ignorable('A'))return 32;
 if(mirrored_codepoint(0x0F3AU)!=0x0F3BU||
    mirrored_codepoint(0x2208U)!=0x220BU||
    mirrored_codepoint(0x2A2BU)!=0x2A2CU)return 17;
 uint32_t bracket_pair=0U;uint8_t bracket_type=0U;
 if(!bidi_bracket(0x0F3AU,&bracket_pair,&bracket_type)||
    bracket_pair!=0x0F3BU||bracket_type!=1U||
    !bidi_bracket(0x0F3BU,&bracket_pair,&bracket_type)||bracket_type!=2U)return 18;
 const uint32_t bracket_text[]={0x05D0U,'A','(','B',')',0x05D1U};
 if(!visual_order_uax9(bracket_text,6U,true,bidi_order,bidi_levels)||
    bidi_levels[2U]!=2U||bidi_levels[4U]!=2U)return 19;
 // First official Unicode 17 BidiCharacterTest vector: nested paired brackets
 // and mixed Hebrew/Latin runs, paragraph level 0.
 const uint32_t official_bidi_brackets[]={0x05D0U,0x05D1U,'(',0x05D2U,0x05D3U,
  '[','&','e','f',']','.',')','g','h'};
 const uint8_t official_bidi_levels[]={1U,1U,0U,1U,1U,0U,0U,0U,0U,0U,0U,0U,0U,0U};
 const uint32_t official_bidi_order[]={1U,0U,2U,4U,3U,5U,6U,7U,8U,9U,10U,11U,12U,13U};
 if(!visual_order_uax9(official_bidi_brackets,14U,false,bidi_order,bidi_levels))return 33;
 for(uint32_t i=0U;i<14U;++i)
  if(bidi_levels[i]!=official_bidi_levels[i]||bidi_order[i]!=official_bidi_order[i])return 34;
 const uint8_t official_bidi_rtl_levels[]={1U,1U,1U,1U,1U,1U,1U,2U,2U,1U,1U,1U,2U,2U};
 const uint32_t official_bidi_rtl_order[]={12U,13U,11U,10U,9U,7U,8U,6U,5U,4U,3U,2U,1U,0U};
 if(!visual_order_uax9(official_bidi_brackets,14U,true,bidi_order,bidi_levels))return 35;
 for(uint32_t i=0U;i<14U;++i)
  if(bidi_levels[i]!=official_bidi_rtl_levels[i]||bidi_order[i]!=official_bidi_rtl_order[i])return 36;
 const uint32_t nested_brackets[]={0x05D0U,'A','(','(','B',')',')',0x05D2U};
 if(!visual_order_uax9(nested_brackets,8U,true,bidi_order,bidi_levels)||
    bidi_levels[2U]!=2U||bidi_levels[3U]!=2U||
    bidi_levels[5U]!=2U||bidi_levels[6U]!=2U)return 20;
 // UAX #29 extended grapheme-cluster boundaries, including Indic and emoji rules.
 const uint32_t accent_cluster[]={'a',0x0301U};
 if(grapheme_break_before(accent_cluster,2U,1U))return 21;
 const uint32_t crlf_cluster[]={0x000DU,0x000AU,'A'};
 if(grapheme_break_before(crlf_cluster,3U,1U)||!grapheme_break_before(crlf_cluster,3U,2U))return 22;
 const uint32_t hangul_cluster[]={0x1100U,0x1161U,0x11A8U};
 if(grapheme_break_before(hangul_cluster,3U,1U)||grapheme_break_before(hangul_cluster,3U,2U))return 23;
 const uint32_t emoji_zwj[]={0x1F469U,0x200DU,0x1F4BBU};
 if(grapheme_break_before(emoji_zwj,3U,1U)||grapheme_break_before(emoji_zwj,3U,2U))return 24;
 const uint32_t regional_flags[]={0x1F1FAU,0x1F1F8U,0x1F1E8U};
 if(grapheme_break_before(regional_flags,3U,1U)||!grapheme_break_before(regional_flags,3U,2U))return 25;
 const uint32_t indic_conjunct[]={0x0915U,0x094DU,0x0937U};
 if(grapheme_break_before(indic_conjunct,3U,2U))return 26;
 const uint32_t prepend_cluster[]={0x0600U,'A'};
 if(grapheme_break_before(prepend_cluster,2U,1U))return 27;
 const uint32_t spacing_mark_cluster[]={0x0915U,0x093EU};
 if(grapheme_break_before(spacing_mark_cluster,2U,1U))return 28;
 const uint32_t marked_lam_alef[]={0x0628U,0x0644U,0x064EU,0x0627U};
 if(!shape_arabic(marked_lam_alef,4U,shaped,8U,&shaped_count)||shaped_count!=3U||
    shaped[1U]!=0xFEFCU||shaped[2U]!=0x064EU)return 15;
 uint32_t grapheme_case_index=0U;
 for(const GraphemeConformanceCase& test:kGraphemeConformanceCases){
  const uint32_t* sequence=kGraphemeConformanceCodepoints+test.offset;
  for(uint32_t i=1U;i<test.count;++i){
   const bool expected=(test.break_mask&(1U<<(i-1U)))!=0U;
   if(grapheme_break_before(sequence,test.count,i)!=expected){
    std::cerr<<"GraphemeBreakTest failure: case "<<grapheme_case_index
             <<", boundary "<<i<<", expected "<<expected<<"\n";
    return 29;
   }
  }
  ++grapheme_case_index;
 }
 std::cout<<"PASS: UTF-8, Arabic shaping, Unicode 17 bidi data, N0, mirroring, all official UAX #29 grapheme vectors, embeddings and isolates\n";
 return EXIT_SUCCESS;
}

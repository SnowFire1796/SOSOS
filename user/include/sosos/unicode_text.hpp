#ifndef SOSOS_UNICODE_TEXT_HPP
#define SOSOS_UNICODE_TEXT_HPP
#include <stdint.h>
namespace sosos::text {
inline constexpr uint32_t kReplacement=0xFFFDU;
enum class Direction:uint8_t { Neutral,LeftToRight,RightToLeft,EuropeanNumber,ArabicNumber,Mark };
struct Decode { uint32_t codepoint;uint8_t bytes;bool valid; };
constexpr bool scalar(uint32_t c) noexcept {return c<=0x10FFFFU&&(c<0xD800U||c>0xDFFFU);}
inline Decode decode_one(const uint8_t* s,uint32_t n) noexcept {
 if(s==nullptr||n==0U)return {kReplacement,0U,false};
 const uint8_t a=s[0];if(a<0x80U)return {a,1U,true};
 uint32_t value=0U;uint32_t count=0U;uint32_t minimum=0U;
 if(a>=0xC2U&&a<=0xDFU){value=a&0x1FU;count=2U;minimum=0x80U;}
 else if(a>=0xE0U&&a<=0xEFU){value=a&0x0FU;count=3U;minimum=0x800U;}
 else if(a>=0xF0U&&a<=0xF4U){value=a&0x07U;count=4U;minimum=0x10000U;}
 else return {kReplacement,1U,false};
 if(n<count)return {kReplacement,1U,false};
 for(uint32_t i=1U;i<count;++i){if((s[i]&0xC0U)!=0x80U)return {kReplacement,1U,false};value=(value<<6U)|(s[i]&0x3FU);}
 if(value<minimum||!scalar(value))return {kReplacement,1U,false};
 return {value,static_cast<uint8_t>(count),true};
}
constexpr bool combining(uint32_t c) noexcept {
 return (c>=0x0300U&&c<=0x036FU)||(c>=0x0483U&&c<=0x0489U)||
        (c>=0x0591U&&c<=0x05BDU)||(c>=0x0610U&&c<=0x061AU)||
        (c>=0x064BU&&c<=0x065FU)||(c>=0x0670U&&c<=0x0670U)||
        (c>=0x06D6U&&c<=0x06EDU)||(c>=0x1AB0U&&c<=0x1AFFU)||
        (c>=0x1DC0U&&c<=0x1DFFU)||(c>=0x20D0U&&c<=0x20FFU)||
        (c>=0xFE00U&&c<=0xFE0FU)||(c>=0xFE20U&&c<=0xFE2FU)||
        (c>=0xE0100U&&c<=0xE01EFU);
}
constexpr Direction direction(uint32_t c) noexcept {
 if(combining(c))return Direction::Mark;
 if((c>=0x0590U&&c<=0x05FFU)||(c>=0x0600U&&c<=0x08FFU)||
    (c>=0xFB1DU&&c<=0xFDFFU)||(c>=0xFE70U&&c<=0xFEFFU)||
    (c>=0x10800U&&c<=0x10FFFU))return Direction::RightToLeft;
 if(c>='0'&&c<='9')return Direction::EuropeanNumber;
 if(c>=0x0660U&&c<=0x0669U)return Direction::ArabicNumber;
 if((c>='A'&&c<='Z')||(c>='a'&&c<='z')||
    (c>=0x00C0U&&c<=0x02AFU)||(c>=0x0370U&&c<=0x058FU))return Direction::LeftToRight;
 return Direction::Neutral;
}
constexpr bool paragraph_rtl(const uint32_t* cps,uint32_t count) noexcept {
 if(cps==nullptr)return false;
 for(uint32_t i=0U;i<count;++i){const Direction d=direction(cps[i]);
  if(d==Direction::RightToLeft)return true;
  if(d==Direction::LeftToRight)return false;}
 return false;
}
// Bounded directional-run reordering. This handles strong RTL/LTR runs and
// numbers inside RTL paragraphs; full UAX #9 embeddings/isolates are not implied.
inline bool visual_order(const uint32_t* cps,uint32_t count,bool base_rtl,
                         uint32_t* order,uint8_t* levels) noexcept {
 if(cps==nullptr||order==nullptr||levels==nullptr||count==0U||count>1024U)return false;
 uint8_t previous=base_rtl?1U:0U;
 for(uint32_t i=0U;i<count;++i){
  const Direction d=direction(cps[i]);uint8_t level=previous;
  if(d==Direction::RightToLeft)level=1U;
  else if(d==Direction::LeftToRight)level=base_rtl?2U:0U;
  else if(d==Direction::EuropeanNumber||d==Direction::ArabicNumber)level=base_rtl?2U:0U;
  else if(d==Direction::Mark){level=previous;}
  else if(d==Direction::Neutral){
   uint32_t next=i+1U;while(next<count&&(direction(cps[next])==Direction::Neutral||
      direction(cps[next])==Direction::Mark))++next;
   if(next<count){
    const Direction nd=direction(cps[next]);
    const uint8_t next_level=nd==Direction::RightToLeft?1U:
     ((nd==Direction::LeftToRight||nd==Direction::EuropeanNumber||nd==Direction::ArabicNumber)?(base_rtl?2U:0U):previous);
    level=next_level==previous?previous:(base_rtl?1U:0U);
   }
  }
  levels[i]=level;order[i]=i;
  if(d==Direction::LeftToRight||d==Direction::RightToLeft)previous=level;
 }
 uint8_t maximum=0U,minimum_odd=0xFFU;
 for(uint32_t i=0U;i<count;++i){if(levels[i]>maximum)maximum=levels[i];if((levels[i]&1U)!=0U&&levels[i]<minimum_odd)minimum_odd=levels[i];}
 if(minimum_odd==0xFFU)return true;
 for(int32_t level=maximum;level>=static_cast<int32_t>(minimum_odd);--level){
  uint32_t i=0U;while(i<count){while(i<count&&levels[order[i]]<level)++i;uint32_t start=i;
   while(i<count&&levels[order[i]]>=level)++i;
   if(i>start){for(uint32_t l=start,r=i-1U;l<r;++l,--r){const uint32_t tmp=order[l];order[l]=order[r];order[r]=tmp;}}
  }
 }
 return true;
}
struct GlyphBitmap { const uint8_t* alpha;uint16_t width,height,stride;int16_t bearing_x,bearing_y;uint16_t advance;uint8_t bitpacked; };
using GlyphLookup=bool(*)(void*,uint32_t,GlyphBitmap*) noexcept;
struct FontFace { void* context;GlyphLookup lookup;uint16_t line_height; };
}
#endif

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



enum class BidiClass:uint8_t{L,R,AL,EN,AN,NSM,WS,ON,BN,LRE,RLE,PDF,LRO,RLO,LRI,RLI,FSI,PDI,B,S,ES,ET,CS};
#include "sosos/unicode_bidi_data.hpp"
#include "sosos/unicode_grapheme_data.hpp"
constexpr BidiClass bidi_class(uint32_t c) noexcept{
 uint32_t lo=0U,hi=static_cast<uint32_t>(sizeof(kBidiRanges)/sizeof(kBidiRanges[0]));
 while(lo<hi){const uint32_t mid=lo+(hi-lo)/2U;const BidiRange& r=kBidiRanges[mid];
  if(c<r.first)hi=mid;else if(c>r.last)lo=mid+1U;else return r.value;}
 return BidiClass::L;
}
constexpr GraphemeBreak grapheme_property(uint32_t cp) noexcept{
 uint32_t lo=0U,hi=static_cast<uint32_t>(sizeof(kGraphemeRanges)/sizeof(kGraphemeRanges[0]));
 while(lo<hi){const uint32_t mid=lo+(hi-lo)/2U;const GraphemeRange& r=kGraphemeRanges[mid];
  if(cp<r.first)hi=mid;else if(cp>r.last)lo=mid+1U;else return r.value;}
 return GraphemeBreak::Other;
}
constexpr IndicConjunctBreak indic_conjunct_property(uint32_t cp) noexcept{
 uint32_t lo=0U,hi=static_cast<uint32_t>(sizeof(kIndicConjunctRanges)/sizeof(kIndicConjunctRanges[0]));
 while(lo<hi){const uint32_t mid=lo+(hi-lo)/2U;const IndicConjunctRange& r=kIndicConjunctRanges[mid];
  if(cp<r.first)hi=mid;else if(cp>r.last)lo=mid+1U;else return r.value;}
 return IndicConjunctBreak::None;
}
constexpr bool extended_pictographic(uint32_t cp) noexcept{
 uint32_t lo=0U,hi=static_cast<uint32_t>(sizeof(kExtendedPictographicRanges)/sizeof(kExtendedPictographicRanges[0]));
 while(lo<hi){const uint32_t mid=lo+(hi-lo)/2U;const auto& r=kExtendedPictographicRanges[mid];
  if(cp<r.first)hi=mid;else if(cp>r.last)lo=mid+1U;else return true;}
 return false;
}
// UAX #29 extended grapheme-cluster boundary rules GB3–GB13/GB999.
inline bool grapheme_break_before(const uint32_t* cps,uint32_t count,uint32_t i) noexcept{
 if(cps==nullptr||i==0U||i>=count)return true;
 const GraphemeBreak a=grapheme_property(cps[i-1U]),b=grapheme_property(cps[i]);
 if(a==GraphemeBreak::CR&&b==GraphemeBreak::LF)return false; // GB3
 if(a==GraphemeBreak::Control||a==GraphemeBreak::CR||a==GraphemeBreak::LF)return true; // GB4
 if(b==GraphemeBreak::Control||b==GraphemeBreak::CR||b==GraphemeBreak::LF)return true; // GB5
 if(a==GraphemeBreak::L&&(b==GraphemeBreak::L||b==GraphemeBreak::V||
    b==GraphemeBreak::LV||b==GraphemeBreak::LVT))return false; // GB6
 if((a==GraphemeBreak::LV||a==GraphemeBreak::V)&&
    (b==GraphemeBreak::V||b==GraphemeBreak::T))return false; // GB7
 if((a==GraphemeBreak::LVT||a==GraphemeBreak::T)&&b==GraphemeBreak::T)return false; // GB8
 if(b==GraphemeBreak::Extend||b==GraphemeBreak::ZWJ)return false; // GB9
 if(b==GraphemeBreak::SpacingMark)return false; // GB9a
 if(a==GraphemeBreak::Prepend)return false; // GB9b
 if(indic_conjunct_property(cps[i])==IndicConjunctBreak::Consonant){ // GB9c
  uint32_t j=i;bool linker=false;
  while(j>0U){const IndicConjunctBreak p=indic_conjunct_property(cps[j-1U]);
   if(p==IndicConjunctBreak::Extend||p==IndicConjunctBreak::Linker){
    if(p==IndicConjunctBreak::Linker)linker=true;--j;continue;}
   if(p==IndicConjunctBreak::Consonant&&linker)return false;
   break;
  }
 }
 if(extended_pictographic(cps[i])&&a==GraphemeBreak::ZWJ){ // GB11
  uint32_t j=i-1U;
  while(j>0U&&grapheme_property(cps[j-1U])==GraphemeBreak::Extend)--j;
  if(j>0U&&extended_pictographic(cps[j-1U]))return false;
 }
 if(a==GraphemeBreak::RegionalIndicator&&b==GraphemeBreak::RegionalIndicator){ // GB12/GB13
  uint32_t count_ri=0U,j=i;
  while(j>0U&&grapheme_property(cps[j-1U])==GraphemeBreak::RegionalIndicator){++count_ri;--j;}
  if((count_ri&1U)!=0U)return false;
 }
 return true; // GB999
}
constexpr bool default_ignorable(uint32_t cp) noexcept{
 uint32_t lo=0U,hi=static_cast<uint32_t>(sizeof(kDefaultIgnorableRanges)/sizeof(kDefaultIgnorableRanges[0]));
 while(lo<hi){const uint32_t mid=lo+(hi-lo)/2U;const DefaultIgnorableRange& r=kDefaultIgnorableRanges[mid];
  if(cp<r.first)hi=mid;else if(cp>r.last)lo=mid+1U;else return true;}
 return false;
}
constexpr bool bidi_format_control(uint32_t cp) noexcept{
 const BidiClass c=bidi_class(cp);
 return c==BidiClass::LRE||c==BidiClass::RLE||c==BidiClass::PDF||
        c==BidiClass::LRO||c==BidiClass::RLO||c==BidiClass::BN||
        c==BidiClass::LRI||c==BidiClass::RLI||c==BidiClass::FSI||c==BidiClass::PDI;
}
inline bool bidi_bracket(uint32_t cp,uint32_t* pair,uint8_t* type) noexcept{
 if(pair==nullptr||type==nullptr)return false;
 uint32_t lo=0U,hi=static_cast<uint32_t>(sizeof(kBidiBrackets)/sizeof(kBidiBrackets[0]));
 while(lo<hi){const uint32_t mid=lo+(hi-lo)/2U;const BidiBracket& b=kBidiBrackets[mid];
  if(cp<b.codepoint)hi=mid;else if(cp>b.codepoint)lo=mid+1U;
  else{*pair=b.pair;*type=b.type;return true;}}
 return false;
}
inline bool paragraph_rtl_uax9(const uint32_t* cps,uint32_t count) noexcept{
 if(cps==nullptr)return false;
 uint32_t isolate_depth=0U;
 for(uint32_t i=0U;i<count;++i){
  const uint32_t cp=cps[i];
  if(cp==0x2066U||cp==0x2067U||cp==0x2068U){++isolate_depth;continue;}
  if(cp==0x2069U){if(isolate_depth>0U)--isolate_depth;continue;}
  if(isolate_depth!=0U)continue;
  const BidiClass c=bidi_class(cp);
  if(c==BidiClass::L)return false;
  if(c==BidiClass::R||c==BidiClass::AL)return true;
 }
 return false;
}
constexpr BidiClass fsi_direction(const uint32_t* p,uint32_t n,uint32_t at,bool rtl) noexcept{
 uint32_t nested=0U;for(uint32_t i=at+1U;i<n;++i){const auto c=bidi_class(p[i]);
  if(c==BidiClass::LRI||c==BidiClass::RLI||c==BidiClass::FSI){++nested;continue;}
  if(c==BidiClass::PDI){if(nested==0U)break;--nested;continue;}if(nested!=0U)continue;
  if(c==BidiClass::L)return BidiClass::L;if(c==BidiClass::R||c==BidiClass::AL)return BidiClass::R;}
 return rtl?BidiClass::R:BidiClass::L;
}
inline uint32_t mirrored_codepoint(uint32_t c) noexcept{
 uint32_t lo=0U,hi=static_cast<uint32_t>(sizeof(kBidiMirrors)/sizeof(kBidiMirrors[0]));
 while(lo<hi){const uint32_t mid=lo+(hi-lo)/2U;const BidiMirror& m=kBidiMirrors[mid];
  if(c<m.codepoint)hi=mid;else if(c>m.codepoint)lo=mid+1U;else return m.mirror;}
 return c;
}
inline bool visual_order_uax9(const uint32_t* cps,uint32_t n,bool rtl,uint32_t* order,uint8_t* levels) noexcept{
 if(cps==nullptr||order==nullptr||levels==nullptr||n==0U||n>1024U)return false;
 struct Status{uint8_t level;int8_t override_dir;bool isolate;};Status stack[126U]{};
 uint32_t top=0U,oe=0U,oi=0U,vi=0U;stack[0]={static_cast<uint8_t>(rtl?1U:0U),0,false};
 BidiClass types[1024U]{};
 for(uint32_t i=0U;i<n;++i){const BidiClass c=bidi_class(cps[i]);const Status cur=stack[top];levels[i]=cur.level;order[i]=i;types[i]=c;
  if(c==BidiClass::RLE||c==BidiClass::RLO||c==BidiClass::LRE||c==BidiClass::LRO){
   types[i]=BidiClass::BN;const uint8_t lev=(c==BidiClass::RLE||c==BidiClass::RLO)?static_cast<uint8_t>((cur.level+1U)|1U):static_cast<uint8_t>((cur.level+2U)&~1U);
   if(oi==0U&&oe==0U&&lev<=125U&&top<125U)stack[++top]={lev,static_cast<int8_t>(c==BidiClass::RLO?-1:(c==BidiClass::LRO?1:0)),false};else if(oi==0U)++oe;continue;}
  if(c==BidiClass::PDF){types[i]=BidiClass::BN;if(oi==0U){if(oe!=0U)--oe;else if(top!=0U&&!stack[top].isolate)--top;}continue;}
  if(c==BidiClass::LRI||c==BidiClass::RLI||c==BidiClass::FSI){
   types[i]=BidiClass::ON;const BidiClass d=c==BidiClass::LRI?BidiClass::L:(c==BidiClass::RLI?BidiClass::R:fsi_direction(cps,n,i,(cur.level&1U)!=0U));
   const uint8_t lev=d==BidiClass::R?static_cast<uint8_t>((cur.level+1U)|1U):static_cast<uint8_t>((cur.level+2U)&~1U);
   if(oi==0U&&oe==0U&&lev<=125U&&top<125U){stack[++top]={lev,0,true};++vi;}else ++oi;continue;}
  if(c==BidiClass::PDI){if(oi!=0U)--oi;else if(vi!=0U){oe=0U;while(top!=0U&&!stack[top].isolate)--top;if(top!=0U)--top;--vi;}
   levels[i]=stack[top].level;types[i]=BidiClass::ON;continue;}
  if(c==BidiClass::B){top=0U;oe=oi=vi=0U;stack[0]={static_cast<uint8_t>(rtl?1U:0U),0,false};}
  if(stack[top].override_dir==1)types[i]=BidiClass::L;else if(stack[top].override_dir==-1)types[i]=BidiClass::R;
 }
 BidiClass prev=rtl?BidiClass::R:BidiClass::L;
 for(uint32_t i=0U;i<n;++i){if(types[i]==BidiClass::NSM)types[i]=(prev==BidiClass::LRI||prev==BidiClass::RLI||prev==BidiClass::FSI||prev==BidiClass::PDI)?BidiClass::ON:prev;else if(types[i]!=BidiClass::BN)prev=types[i];}
 BidiClass strong=rtl?BidiClass::R:BidiClass::L;
 for(uint32_t i=0U;i<n;++i){if(types[i]==BidiClass::L||types[i]==BidiClass::R||types[i]==BidiClass::AL)strong=types[i];else if(types[i]==BidiClass::EN&&strong==BidiClass::AL)types[i]=BidiClass::AN;}
 for(uint32_t i=0U;i<n;++i)if(types[i]==BidiClass::AL)types[i]=BidiClass::R;
 for(uint32_t i=1U;i+1U<n;++i){if(types[i]==BidiClass::ES&&types[i-1U]==BidiClass::EN&&types[i+1U]==BidiClass::EN)types[i]=BidiClass::EN;
  else if(types[i]==BidiClass::CS&&types[i-1U]==types[i+1U]&&(types[i-1U]==BidiClass::EN||types[i-1U]==BidiClass::AN))types[i]=types[i-1U];}
 for(uint32_t i=0U;i<n;){if(types[i]!=BidiClass::ET){++i;continue;}const uint32_t start=i;while(i<n&&types[i]==BidiClass::ET)++i;
  if((start!=0U&&types[start-1U]==BidiClass::EN)||(i<n&&types[i]==BidiClass::EN))for(uint32_t j=start;j<i;++j)types[j]=BidiClass::EN;}
 for(uint32_t i=0U;i<n;++i)if(types[i]==BidiClass::ES||types[i]==BidiClass::ET||types[i]==BidiClass::CS)types[i]=BidiClass::ON;
 strong=rtl?BidiClass::R:BidiClass::L;for(uint32_t i=0U;i<n;++i){if(types[i]==BidiClass::L||types[i]==BidiClass::R)strong=types[i];else if(types[i]==BidiClass::EN&&strong==BidiClass::L)types[i]=BidiClass::L;}
 // N0: resolve paired brackets using the Unicode 17 Bidi_Paired_Bracket data.
 struct OpenBracket{uint32_t index,pair;};struct BracketPair{uint32_t open,close;};
 OpenBracket opens[63U]{};BracketPair pairs[63U]{};uint32_t open_count=0U,pair_count=0U;
 for(uint32_t i=0U;i<n;++i){
  const BidiClass source_class=bidi_class(cps[i]);
  if(cps[i]==0x2066U||cps[i]==0x2067U||cps[i]==0x2068U||
     cps[i]==0x2069U||source_class==BidiClass::B){open_count=0U;continue;}
  uint32_t pair=0U;uint8_t kind=0U;if(!bidi_bracket(cps[i],&pair,&kind))continue;
  if(kind==1U){if(open_count<63U)opens[open_count++]={i,pair};}
  else{
   uint32_t found=open_count;
   while(found>0U){--found;if(opens[found].pair==cps[i])break;}
   if(open_count!=0U&&opens[found].pair==cps[i]&&pair_count<63U){
    pairs[pair_count++]={opens[found].index,i};open_count=found;
   }
  }
 }
 for(uint32_t i=1U;i<pair_count;++i){const BracketPair value=pairs[i];uint32_t j=i;
  while(j>0U&&pairs[j-1U].open>value.open){pairs[j]=pairs[j-1U];--j;}pairs[j]=value;}
 for(uint32_t p=0U;p<pair_count;++p){
  const uint32_t open=pairs[p].open,close=pairs[p].close;
  const BidiClass embedding=(levels[open]&1U)!=0U?BidiClass::R:BidiClass::L;
  const BidiClass opposite=embedding==BidiClass::L?BidiClass::R:BidiClass::L;
  bool has_embedding=false,has_opposite=false;
  for(uint32_t j=open+1U;j<close;++j){
   BidiClass t=types[j];if(t==BidiClass::EN||t==BidiClass::AN)t=BidiClass::R;
   if(t==embedding)has_embedding=true;else if(t==opposite)has_opposite=true;
  }
  BidiClass resolved=BidiClass::ON;
  if(has_embedding)resolved=embedding;
  else if(has_opposite){
   BidiClass preceding=embedding;
   for(uint32_t j=open;j>0U;){--j;BidiClass t=types[j];
    if(t==BidiClass::EN||t==BidiClass::AN)t=BidiClass::R;
    if(t==BidiClass::L||t==BidiClass::R){preceding=t;break;}}
   resolved=preceding==opposite?opposite:embedding;
  }
  if(resolved==BidiClass::L||resolved==BidiClass::R){
   types[open]=resolved;types[close]=resolved;
   if(close+1U<n&&types[close+1U]==BidiClass::NSM)types[close+1U]=resolved;
  }
 }
 auto neutral=[](BidiClass c) noexcept{return c==BidiClass::ON||c==BidiClass::WS||c==BidiClass::S||c==BidiClass::B||c==BidiClass::LRI||c==BidiClass::RLI||c==BidiClass::FSI||c==BidiClass::PDI||c==BidiClass::BN;};
 auto strong_type=[](BidiClass c) noexcept{return (c==BidiClass::EN||c==BidiClass::AN)?BidiClass::R:c;};
 for(uint32_t i=0U;i<n;){if(!neutral(types[i])){++i;continue;}const uint32_t start=i;while(i<n&&neutral(types[i]))++i;
  BidiClass before=start==0U?((levels[start]&1U)?BidiClass::R:BidiClass::L):strong_type(types[start-1U]);
  BidiClass after=i==n?((levels[start]&1U)?BidiClass::R:BidiClass::L):strong_type(types[i]);
  if(before!=BidiClass::L&&before!=BidiClass::R)before=(levels[start]&1U)?BidiClass::R:BidiClass::L;
  if(after!=BidiClass::L&&after!=BidiClass::R)after=(levels[start]&1U)?BidiClass::R:BidiClass::L;
  const BidiClass resolved=before==after?before:((levels[start]&1U)?BidiClass::R:BidiClass::L);for(uint32_t j=start;j<i;++j)types[j]=resolved;}
 for(uint32_t i=0U;i<n;++i){uint8_t lev=levels[i];if((lev&1U)==0U){if(types[i]==BidiClass::R&&lev<125U)++lev;else if((types[i]==BidiClass::EN||types[i]==BidiClass::AN)&&lev<124U)lev=static_cast<uint8_t>(lev+2U);}
  else if((types[i]==BidiClass::L||types[i]==BidiClass::EN||types[i]==BidiClass::AN)&&lev<125U)++lev;levels[i]=lev;}
 for(uint32_t i=0U;i<n;++i)if(types[i]==BidiClass::B||types[i]==BidiClass::S){levels[i]=static_cast<uint8_t>(rtl?1U:0U);uint32_t j=i;
  while(j>0U&&(types[j-1U]==BidiClass::WS||types[j-1U]==BidiClass::BN)){--j;levels[j]=static_cast<uint8_t>(rtl?1U:0U);}}
 for(uint32_t i=n;i>0U;--i){const uint32_t j=i-1U;if(types[j]==BidiClass::WS||types[j]==BidiClass::BN)levels[j]=static_cast<uint8_t>(rtl?1U:0U);else break;}
 uint8_t max=0U,minodd=0xFFU;for(uint32_t i=0U;i<n;++i){if(levels[i]>max)max=levels[i];if((levels[i]&1U)!=0U&&levels[i]<minodd)minodd=levels[i];}
 if(minodd!=0xFFU)for(int32_t lev=max;lev>=static_cast<int32_t>(minodd);--lev){uint32_t i=0U;while(i<n){while(i<n&&levels[order[i]]<lev)++i;const uint32_t start=i;while(i<n&&levels[order[i]]>=lev)++i;
  if(i>start)for(uint32_t l=start,r=i-1U;l<r;++l,--r){const uint32_t tmp=order[l];order[l]=order[r];order[r]=tmp;}}}
 // Input is capped at 1024 scalars, so 16-bit indices halve this
 // temporary cluster map without truncation and keep Ring 3 stack use bounded.
 struct Cluster{uint16_t start,end,pos;};Cluster clusters[1024U]{};uint32_t cc=0U;
 for(uint32_t i=0U;i<n;){const uint32_t start=i++;while(i<n&&!grapheme_break_before(cps,n,i))++i;
  clusters[cc++]={static_cast<uint16_t>(start),static_cast<uint16_t>(i),0U};}
 for(uint32_t c=0U;c<cc;++c){uint32_t p=0U;while(p<n&&order[p]!=clusters[c].start)++p;clusters[c].pos=static_cast<uint16_t>(p);}
 for(uint32_t i=1U;i<cc;++i){const Cluster v=clusters[i];uint32_t j=i;while(j>0U&&clusters[j-1U].pos>v.pos){clusters[j]=clusters[j-1U];--j;}clusters[j]=v;}
 uint32_t out=0U;for(uint32_t c=0U;c<cc;++c)for(uint32_t j=clusters[c].start;j<clusters[c].end;++j)order[out++]=j;
 return out==n;
}

struct ArabicForms { uint32_t base,isolated,final_form,initial,medial; };
inline constexpr ArabicForms kArabicForms[] = {
 {0x621U,0xFE80U,0U,0U,0U},
 {0x622U,0xFE81U,0xFE82U,0U,0U},
 {0x623U,0xFE83U,0xFE84U,0U,0U},
 {0x624U,0xFE85U,0xFE86U,0U,0U},
 {0x625U,0xFE87U,0xFE88U,0U,0U},
 {0x626U,0xFE89U,0xFE8AU,0xFE8BU,0xFE8CU},
 {0x627U,0xFE8DU,0xFE8EU,0U,0U},
 {0x628U,0xFE8FU,0xFE90U,0xFE91U,0xFE92U},
 {0x629U,0xFE93U,0xFE94U,0U,0U},
 {0x62AU,0xFE95U,0xFE96U,0xFE97U,0xFE98U},
 {0x62BU,0xFE99U,0xFE9AU,0xFE9BU,0xFE9CU},
 {0x62CU,0xFE9DU,0xFE9EU,0xFE9FU,0xFEA0U},
 {0x62DU,0xFEA1U,0xFEA2U,0xFEA3U,0xFEA4U},
 {0x62EU,0xFEA5U,0xFEA6U,0xFEA7U,0xFEA8U},
 {0x62FU,0xFEA9U,0xFEAAU,0U,0U},
 {0x630U,0xFEABU,0xFEACU,0U,0U},
 {0x631U,0xFEADU,0xFEAEU,0U,0U},
 {0x632U,0xFEAFU,0xFEB0U,0U,0U},
 {0x633U,0xFEB1U,0xFEB2U,0xFEB3U,0xFEB4U},
 {0x634U,0xFEB5U,0xFEB6U,0xFEB7U,0xFEB8U},
 {0x635U,0xFEB9U,0xFEBAU,0xFEBBU,0xFEBCU},
 {0x636U,0xFEBDU,0xFEBEU,0xFEBFU,0xFEC0U},
 {0x637U,0xFEC1U,0xFEC2U,0xFEC3U,0xFEC4U},
 {0x638U,0xFEC5U,0xFEC6U,0xFEC7U,0xFEC8U},
 {0x639U,0xFEC9U,0xFECAU,0xFECBU,0xFECCU},
 {0x63AU,0xFECDU,0xFECEU,0xFECFU,0xFED0U},
 {0x641U,0xFED1U,0xFED2U,0xFED3U,0xFED4U},
 {0x642U,0xFED5U,0xFED6U,0xFED7U,0xFED8U},
 {0x643U,0xFED9U,0xFEDAU,0xFEDBU,0xFEDCU},
 {0x644U,0xFEDDU,0xFEDEU,0xFEDFU,0xFEE0U},
 {0x645U,0xFEE1U,0xFEE2U,0xFEE3U,0xFEE4U},
 {0x646U,0xFEE5U,0xFEE6U,0xFEE7U,0xFEE8U},
 {0x647U,0xFEE9U,0xFEEAU,0xFEEBU,0xFEECU},
 {0x648U,0xFEEDU,0xFEEEU,0U,0U},
 {0x649U,0xFEEFU,0xFEF0U,0U,0U},
 {0x64AU,0xFEF1U,0xFEF2U,0xFEF3U,0xFEF4U},
 {0x671U,0xFB50U,0xFB51U,0U,0U},
 {0x679U,0xFB66U,0xFB67U,0xFB68U,0xFB69U},
 {0x67AU,0xFB5EU,0xFB5FU,0xFB60U,0xFB61U},
 {0x67BU,0xFB52U,0xFB53U,0xFB54U,0xFB55U},
 {0x67EU,0xFB56U,0xFB57U,0xFB58U,0xFB59U},
 {0x67FU,0xFB62U,0xFB63U,0xFB64U,0xFB65U},
 {0x680U,0xFB5AU,0xFB5BU,0xFB5CU,0xFB5DU},
 {0x683U,0xFB76U,0xFB77U,0xFB78U,0xFB79U},
 {0x684U,0xFB72U,0xFB73U,0xFB74U,0xFB75U},
 {0x686U,0xFB7AU,0xFB7BU,0xFB7CU,0xFB7DU},
 {0x687U,0xFB7EU,0xFB7FU,0xFB80U,0xFB81U},
 {0x688U,0xFB88U,0xFB89U,0U,0U},
 {0x691U,0xFB8CU,0xFB8DU,0U,0U},
 {0x698U,0xFB8AU,0xFB8BU,0U,0U},
 {0x6A4U,0xFB6AU,0xFB6BU,0xFB6CU,0xFB6DU},
 {0x6A6U,0xFB6EU,0xFB6FU,0xFB70U,0xFB71U},
 {0x6A9U,0xFB8EU,0xFB8FU,0xFB90U,0xFB91U},
 {0x6AFU,0xFB92U,0xFB93U,0xFB94U,0xFB95U},
 {0x6B1U,0xFB9AU,0xFB9BU,0xFB9CU,0xFB9DU},
 {0x6B3U,0xFB96U,0xFB97U,0xFB98U,0xFB99U},
 {0x6BAU,0xFB9EU,0xFB9FU,0U,0U},
 {0x6BBU,0xFBA0U,0xFBA1U,0xFBA2U,0xFBA3U},
 {0x6BEU,0xFBAAU,0xFBABU,0xFBACU,0xFBADU},
 {0x6C0U,0xFBA4U,0xFBA5U,0U,0U},
 {0x6C1U,0xFBA6U,0xFBA7U,0xFBA8U,0xFBA9U},
 {0x6C5U,0xFBE0U,0xFBE1U,0U,0U},
 {0x6C6U,0xFBD9U,0xFBDAU,0U,0U},
 {0x6C7U,0xFBD7U,0xFBD8U,0U,0U},
 {0x6C8U,0xFBDBU,0xFBDCU,0U,0U},
 {0x6C9U,0xFBE2U,0xFBE3U,0U,0U},
 {0x6CBU,0xFBDEU,0xFBDFU,0U,0U},
 {0x6CCU,0xFBFCU,0xFBFDU,0xFBFEU,0xFBFFU},
 {0x6D0U,0xFBE4U,0xFBE5U,0xFBE6U,0xFBE7U},
 {0x6D2U,0xFBAEU,0xFBAFU,0U,0U}
};
inline const ArabicForms* arabic_forms(uint32_t cp) noexcept {
 for(const auto& item:kArabicForms)if(item.base==cp)return &item;
 return nullptr;
}
inline bool arabic_joins_previous(uint32_t cp) noexcept {
 if(cp==0x0640U||cp==0x200DU)return true;
 const ArabicForms* f=arabic_forms(cp);return f!=nullptr&&f->final_form!=0U;
}
inline bool arabic_joins_next(uint32_t cp) noexcept {
 if(cp==0x0640U||cp==0x200DU)return true;
 const ArabicForms* f=arabic_forms(cp);return f!=nullptr&&f->initial!=0U;
}
inline uint32_t arabic_ligature(uint32_t alef,bool joined) noexcept {
 if(alef==0x0622U)return joined?0xFEF6U:0xFEF5U;
 if(alef==0x0623U)return joined?0xFEF8U:0xFEF7U;
 if(alef==0x0625U)return joined?0xFEFAU:0xFEF9U;
 if(alef==0x0627U)return joined?0xFEFCU:0xFEFBU;
 return 0U;
}
inline bool shape_arabic(const uint32_t* input,uint32_t count,uint32_t* output,
                         uint32_t capacity,uint32_t* output_count) noexcept {
 if(input==nullptr||output==nullptr||output_count==nullptr||count==0U||
    count>1024U||capacity<count)return false;
 uint32_t out=0U;
 for(uint32_t i=0U;i<count;++i){
  const uint32_t cp=input[i];
  if(cp==0x0644U&&i+1U<count){
   uint32_t next=i+1U;while(next<count&&combining(input[next]))++next;
   uint32_t prev=i;while(prev>0U&&combining(input[prev-1U]))--prev;
   const uint32_t lig=next<count?arabic_ligature(input[next],prev>0U&&arabic_joins_next(input[prev-1U])):0U;
   if(lig!=0U){output[out++]=lig;for(uint32_t mark=i+1U;mark<next;++mark)output[out++]=input[mark];i=next;continue;}
  }
  const ArabicForms* f=arabic_forms(cp);
  if(f==nullptr||combining(cp)){output[out++]=cp;continue;}
  uint32_t prev=i;
  while(prev>0U&&combining(input[prev-1U]))--prev;
  const bool joins_prev=prev>0U&&arabic_joins_next(input[prev-1U])&&arabic_joins_previous(cp);
  uint32_t next=i+1U;
  while(next<count&&combining(input[next]))++next;
  const bool joins_next=next<count&&arabic_joins_next(cp)&&arabic_joins_previous(input[next]);
  uint32_t form=f->isolated;
  if(joins_prev&&joins_next&&f->medial!=0U)form=f->medial;
  else if(joins_prev&&f->final_form!=0U)form=f->final_form;
  else if(joins_next&&f->initial!=0U)form=f->initial;
  output[out++]=form;
 }
 *output_count=out;return true;
}

struct GlyphBitmap { const uint8_t* alpha;uint16_t width,height,stride;int16_t bearing_x,bearing_y;uint16_t advance;uint8_t bitpacked; };
using GlyphLookup=bool(*)(void*,uint32_t,GlyphBitmap*) noexcept;
struct FontFace { void* context;GlyphLookup lookup;uint16_t line_height; };
}
#endif

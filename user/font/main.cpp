#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/font_service_protocol.hpp"
#include "sosos/software_renderer.hpp"
#include <stdint.h>
namespace {
struct CacheEntry { uint32_t codepoint;uint32_t age;uint8_t bitmap[32U];uint16_t width,height,stride,advance;bool valid; };
CacheEntry cache[64U]{};
uint32_t clock_tick=1U;
uint64_t number(const char* s) noexcept {
 if(s==nullptr||s[0]=='\0')return 0U;uint64_t v=0U;
 for(uint32_t i=0U;s[i]!='\0';++i){if(s[i]<'0'||s[i]>'9')return 0U;const uint64_t d=static_cast<uint64_t>(s[i]-'0');if(v>(UINT64_MAX-d)/10U)return 0U;v=v*10U+d;}
 return v;
}
void log(const char* s) noexcept {uint32_t n=0U;while(s[n]!='\0')++n;(void)sosos::user::console_write(s,n);}
bool build_glyph(uint32_t cp,CacheEntry* out) noexcept {
 if(out==nullptr||cp>0x7FU)return false;
 char c=static_cast<char>(cp);if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');
 const auto g=sosos::render::glyph(c);
 *out={};out->codepoint=cp;out->width=5U;out->height=7U;out->stride=1U;out->advance=6U;out->valid=true;
 for(uint32_t y=0U;y<7U;++y)out->bitmap[y]=g.rows[y];
 return true;
}
CacheEntry* lookup(uint32_t cp) noexcept {
 for(auto& entry:cache)if(entry.valid&&entry.codepoint==cp){entry.age=clock_tick++;if(clock_tick==0U)clock_tick=1U;return &entry;}
 uint32_t victim=0U;
 for(uint32_t i=0U;i<64U;++i){if(!cache[i].valid){victim=i;break;}if(cache[i].age<cache[victim].age)victim=i;}
 CacheEntry next{};if(!build_glyph(cp,&next))return nullptr;
 next.age=clock_tick++;if(clock_tick==0U)clock_tick=1U;cache[victim]=next;return &cache[victim];
}
bool hello(uint64_t endpoint) noexcept {
 const sosos::service::MessageHeader h{sosos::service::kProtocolVersion,sosos::font::kServiceId,
  static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
 for(uint32_t i=0U;i<100000U;++i){if(sosos::user::ipc_send(endpoint,&h,sizeof(h)).ok())return true;(void)sosos::user::yield();}
 return false;
}
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc<3U)return 70;
 const uint64_t manager=number(argv[1]),requests=number(argv[2]);
 if(manager==0U||requests==0U||!hello(manager))return 71;
 log("SOSOS: PASS: independent Ring 3 Font Service online; bounded 64-entry glyph cache\n");
 for(;;){
  alignas(8) sosos::font::LookupRequest request{};uint32_t sender=0U;
  const auto received=sosos::user::ipc_receive_from(requests,&request,sizeof(request),&sender,1000U);
  if(!received.ok()||received.value!=static_cast<int64_t>(sizeof(request))||sender==0U||
     !sosos::font::valid_lookup(request))continue;
  sosos::font::GlyphReply reply{};reply.header={sosos::service::kProtocolVersion,
   sosos::font::kServiceId,static_cast<uint16_t>(sosos::font::Operation::Lookup),
   request.header.request_id,static_cast<uint32_t>(sizeof(reply)-sizeof(reply.header)),0};
  reply.codepoint=request.codepoint;
  CacheEntry* glyph=lookup(request.codepoint);
  static bool first_request=false;
  if(!first_request){log("SOSOS: PASS: Font Service served its first glyph request over IPC\\n");first_request=true;}
  if(glyph==nullptr){reply.header.status=-1;}
  else{
   reply.width=glyph->width;reply.height=glyph->height;reply.stride=glyph->stride;reply.advance=glyph->advance;
   for(uint32_t i=0U;i<sizeof(reply.bitmap);++i)reply.bitmap[i]=glyph->bitmap[i];
  }
  (void)sosos::user::ipc_send(request.response_endpoint,&reply,sizeof(reply));
 }
}

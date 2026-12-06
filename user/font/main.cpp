// Amiri bitmap data is licensed under SIL OFL 1.1; see third_party/amiri/OFL-Amiri.txt.
#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/font_service_protocol.hpp"
#include "sosos/unicode_text.hpp"
#include "sosos/vmm_paging.hpp"
#include "../../third_party/amiri/ArabicFont_Amiri16.h"
#include <stdint.h>
namespace {
constexpr uint64_t kCacheBase=64ULL*1024ULL*1024ULL*1024ULL+224ULL*1024ULL*1024ULL;
constexpr uint32_t kCachePages=4U,kCacheSlots=32U,kSlotBytes=512U;
constexpr uint64_t kCachePermissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
struct CacheEntry {
 uint32_t codepoint,age,owner_pid,offset;
 uint16_t width,height,stride,advance;
 int16_t x_offset,y_offset;
 uint16_t references;
 bool valid;
};
CacheEntry cache[kCacheSlots]{};
sosos::font::LeaseTable<64U> leases{};
uint8_t* cache_bytes=nullptr;
uint64_t cache_handle=0U;
uint32_t clock_tick=1U;
bool first_request=false;
uint64_t number(const char* s) noexcept {
 if(s==nullptr||s[0]=='\0')return 0U;uint64_t v=0U;
 for(uint32_t i=0U;s[i]!='\0';++i){if(s[i]<'0'||s[i]>'9')return 0U;const uint64_t d=static_cast<uint64_t>(s[i]-'0');if(v>(UINT64_MAX-d)/10U)return 0U;v=v*10U+d;}
 return v;
}
void log(const char* s) noexcept {uint32_t n=0U;while(s[n]!='\0')++n;(void)sosos::user::console_write(s,n);}
const ArabicGlyph* find_glyph(uint32_t cp) noexcept {
 uint32_t low=0U,high=ArabicFont_Amiri16.glyphCount;
 while(low<high){
  const uint32_t mid=low+(high-low)/2U;
  const uint32_t candidate=ArabicFont_Amiri16_glyphs[mid].codepoint;
  if(candidate==cp)return &ArabicFont_Amiri16_glyphs[mid];
  if(candidate<cp)low=mid+1U;else high=mid;
 }
 return nullptr;
}
const ArabicGlyph* resolve_glyph(uint32_t cp) noexcept {
 const ArabicGlyph* glyph=find_glyph(cp);if(glyph!=nullptr)return glyph;
 const sosos::text::ArabicForms* forms=sosos::text::arabic_forms(cp);
 if(forms!=nullptr&&forms->isolated!=0U){glyph=find_glyph(forms->isolated);if(glyph!=nullptr)return glyph;}
 return find_glyph(0x003FU);
}
bool rasterize(uint32_t cp,uint32_t sender,CacheEntry** result) noexcept {
 if(result==nullptr||cache_bytes==nullptr||sender==0U)return false;
 for(auto& entry:cache){
  if(entry.valid&&entry.codepoint==cp){
   // A pinned cache slot is private to its current borrower. Keep searching
   // so concurrent clients can receive a duplicate glyph in another slot.
   if(!sosos::font::cache_entry_can_serve(entry.owner_pid,sender,entry.references))continue;
   if(entry.references==UINT16_MAX)continue;
   entry.owner_pid=sender;++entry.references;entry.age=clock_tick++;if(clock_tick==0U)clock_tick=1U;
   *result=&entry;return true;
  }
 }
 uint32_t victim=kCacheSlots;
 for(uint32_t i=0U;i<kCacheSlots;++i){
  if(!cache[i].valid){victim=i;break;}
  if(cache[i].references==0U&&(victim==kCacheSlots||cache[i].age<cache[victim].age))victim=i;
 }
 if(victim==kCacheSlots)return false;
 const ArabicGlyph* glyph=resolve_glyph(cp);
 if(glyph==nullptr||glyph->width>32U||glyph->height>32U||glyph->xAdvance>64U)return false;
 const bool blank=glyph->width==0U||glyph->height==0U;
 const uint16_t width=blank?1U:glyph->width,height=blank?1U:glyph->height;
 const uint32_t stride=(static_cast<uint32_t>(width)+1U)/2U;
 const uint32_t destination_bytes=stride*height;
 const uint32_t source_bytes=(static_cast<uint32_t>(glyph->width)*glyph->height+1U)/2U;
 if(destination_bytes>kSlotBytes||(!blank&&(glyph->bitmapIndex>sizeof(ArabicFont_Amiri16_bitmap)||
    source_bytes>sizeof(ArabicFont_Amiri16_bitmap)-glyph->bitmapIndex)))return false;
 CacheEntry& entry=cache[victim];
 const uint32_t offset=victim*kSlotBytes;
 for(uint32_t i=0U;i<kSlotBytes;++i)cache_bytes[offset+i]=0U;
 if(!blank)for(uint32_t y=0U;y<height;++y){
  for(uint32_t x=0U;x<width;++x){
   const uint32_t source_index=y*glyph->width+x;
   const uint8_t source=ArabicFont_Amiri16_bitmap[glyph->bitmapIndex+(source_index>>1U)];
   const uint8_t alpha=(source_index&1U)!=0U?static_cast<uint8_t>(source&0x0FU):static_cast<uint8_t>(source>>4U);
   const uint32_t destination=offset+y*stride+x/2U;
   if((x&1U)!=0U)cache_bytes[destination]=static_cast<uint8_t>(cache_bytes[destination]|alpha);
   else cache_bytes[destination]=static_cast<uint8_t>(cache_bytes[destination]|static_cast<uint8_t>(alpha<<4U));
  }
 }
 entry={cp,clock_tick++,sender,offset,width,height,
  static_cast<uint16_t>(stride),glyph->xAdvance,glyph->xOffset,glyph->yOffset,1U,true};
 if(clock_tick==0U)clock_tick=1U;
 *result=&entry;return true;
}
bool hello(uint64_t endpoint) noexcept {
 const sosos::service::MessageHeader h{sosos::service::kProtocolVersion,sosos::font::kServiceId,
  static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
 for(uint32_t i=0U;i<100000U;++i){if(sosos::user::ipc_send(endpoint,&h,sizeof(h)).ok())return true;(void)sosos::user::yield();}
 return false;
}
bool send_glyph_reply(uint64_t endpoint,const sosos::font::GlyphReply& reply) noexcept{
 return sosos::user::ipc_send_timed(endpoint,&reply,sizeof(reply),100U).ok();
}

void release_slot(uint32_t slot,uint32_t sender) noexcept {
 if(slot>=kCacheSlots)return;CacheEntry& entry=cache[slot];
 if(!entry.valid||entry.owner_pid!=sender||entry.references==0U)return;
 --entry.references;if(entry.references==0U)entry.owner_pid=0U;
}
bool release_lease(uint32_t sender,uint32_t request_id,uint32_t slot) noexcept {
 if(slot>=kCacheSlots||!leases.release(sender,request_id,static_cast<uint16_t>(slot)))return false;
 release_slot(slot,sender);return true;
}
void reap_dead_client_leases() noexcept {
 uint32_t owners[64U]{};uint32_t owner_count=0U;
 for(const auto& lease:leases.entries){
  if(!lease.used)continue;
  bool seen=false;for(uint32_t i=0U;i<owner_count;++i)if(owners[i]==lease.owner_pid)seen=true;
  if(!seen&&owner_count<64U)owners[owner_count++]=lease.owner_pid;
 }
 for(uint32_t i=0U;i<owner_count;++i){
  const uint32_t owner=owners[i];
  const auto alive=sosos::user::process_alive(owner);
  if(!alive.ok()||alive.value!=0)continue;
  uint16_t slots[64U]{};uint32_t released=0U;
  if(!leases.release_owner(owner,slots,64U,&released))continue;
  for(uint32_t j=0U;j<released;++j)release_slot(slots[j],owner);
  if(released!=0U)log("SOSOS: PASS: Font Service recovered abandoned glyph leases after client exit\n");
 }
}
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc<3U)return 70;
 const uint64_t manager=number(argv[1]),requests=number(argv[2]);
 if(manager==0U||requests==0U)return 71;
 const auto shared=sosos::user::shared_create(kCachePages);
 if(!shared.ok()||shared.value==0)return 72;
 cache_handle=static_cast<uint64_t>(shared.value);
 if(!sosos::user::shared_map(cache_handle,0U,kCacheBase,kCachePermissions).ok()){
  (void)sosos::user::shared_revoke(cache_handle);return 73;
 }
 cache_bytes=reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(kCacheBase));
 const auto self=sosos::user::process_self_id();
 if(!self.ok()||self.value<=0||self.value>UINT32_MAX)return 75;
 const auto liveness=sosos::user::process_alive(static_cast<uint32_t>(self.value));
 if(!liveness.ok()||liveness.value!=1)return 75;
 if(!hello(manager))return 74;
 log("SOSOS: PASS: Font Service process-liveness permission ready for crash-safe lease reclamation\n");
 log("SOSOS: PASS: independent Ring 3 Font Service online with Amiri16 Unicode bitmap data and bounded glyph cache\n");
 for(;;){
  alignas(8) sosos::font::LookupRequest request{};uint32_t sender=0U;
  const auto received=sosos::user::ipc_receive_from(requests,&request,sizeof(request),&sender,100U);
  if(!received.ok()){if(received.value==-4)reap_dead_client_leases();continue;}
  if(received.value!=static_cast<int64_t>(sizeof(request))||sender==0U)continue;
  static bool first_received=false;if(!first_received){log("SOSOS: DEBUG: Font Service received first IPC request\n");first_received=true;}
  if(sosos::font::valid_release(request)){
   (void)release_lease(sender,request.header.request_id,request.codepoint);continue;
  }
  if(!sosos::font::valid_lookup(request)){if(!first_request)log("SOSOS: DEBUG: Font Service rejected malformed lookup request\n");continue;}
  static uint32_t sweep_counter=0U;if(++sweep_counter>=64U){sweep_counter=0U;reap_dead_client_leases();}
  sosos::font::GlyphReply reply{};reply.header={sosos::service::kProtocolVersion,
   sosos::font::kServiceId,static_cast<uint16_t>(sosos::font::Operation::Lookup),
   request.header.request_id,static_cast<uint32_t>(sizeof(reply)-sizeof(reply.header)),0};
  reply.codepoint=request.codepoint;
  CacheEntry* glyph=nullptr;bool glyph_acquired=false;
  if(!rasterize(request.codepoint,sender,&glyph)){
   if(!first_request)log("SOSOS: DEBUG: Font glyph rasterization failed\n");
   reply.header.status=-1;
  }else{
   const uint32_t slot=static_cast<uint32_t>(glyph-cache);
   if(!leases.acquire(sender,request.header.request_id,static_cast<uint16_t>(slot))){
    release_slot(slot,sender);
    if(!first_request)log("SOSOS: DEBUG: Font lease table full or duplicate request ID\n");
    reply.header.status=-1;
   }else{
    glyph_acquired=true;
    if(!sosos::user::shared_grant(cache_handle,sender).ok()){
     (void)release_lease(sender,request.header.request_id,slot);glyph_acquired=false;
     if(!first_request)log("SOSOS: DEBUG: Font shared grant failed\n");
     reply.header.status=-1;
    }else{
     if(!first_request){log("SOSOS: PASS: Font Service served its first Unicode glyph request over IPC\n");first_request=true;}
     reply.shared_handle=cache_handle;reply.bitmap_offset=glyph->offset;
     reply.width=glyph->width;reply.height=glyph->height;reply.stride=glyph->stride;
     reply.advance=glyph->advance;reply.x_offset=glyph->x_offset;reply.y_offset=glyph->y_offset;
     reply.slot=static_cast<uint16_t>(slot);
    }
   }
  }
  const bool sent=send_glyph_reply(request.response_endpoint,reply);
  if(!sent){if(glyph_acquired)(void)release_lease(sender,request.header.request_id,reply.slot);
   log("SOSOS: WARN: Font Service could not enqueue glyph reply\n");}
 }
}

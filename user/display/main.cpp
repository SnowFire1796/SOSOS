#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/desktop_protocol.hpp"
#include "sosos/software_renderer.hpp"
#include "sosos/display_service.hpp"
#include "sosos/service_stacking.hpp"
#include "sosos/font_service_protocol.hpp"
#include "sosos/vmm_paging.hpp"
#include <stdint.h>

namespace {
constexpr uint64_t kCanvasBase=64ULL*1024ULL*1024ULL*1024ULL+64ULL*1024ULL*1024ULL;
constexpr uint64_t kCanvasPermissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;
constexpr uint64_t kClientPermissions=sosos::vmm::kUser|sosos::vmm::kNoExecute;
struct ClientSlot {
 bool reserved;bool attached;uint16_t reserved16;
 uint32_t owner_pid;uint32_t width;uint32_t height;uint32_t stride;
 uint32_t pages;int32_t x;int32_t y;uint32_t z_order;uint64_t mapping_base;uint64_t shared_handle;
 sosos::display::Handle surface;
};
sosos::font::RequestIdSequence g_font_request_ids{1U};
bool g_font_first_lookup_logged=false;
uint32_t pages_for(uint64_t pixels) noexcept {
 if(pixels==0U||pixels>1920ULL*1080ULL)return 0U;
 const uint64_t bytes=pixels*sizeof(uint32_t);
 const uint64_t pages=(bytes+4095ULL)/4096ULL;
 return pages>2048ULL?0U:static_cast<uint32_t>(pages);
}
uint64_t parse_handle(const char* text) noexcept {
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

void diagnostic(const char* text) noexcept;
bool send_font_message(uint64_t endpoint,const sosos::font::LookupRequest& request) noexcept{
 return sosos::user::ipc_send_timed(endpoint,&request,sizeof(request),100U).ok();
}
bool font_text(sosos::render::Surface& target,uint64_t endpoint,uint64_t response,
               uint32_t font_pid,int32_t x,int32_t y,const char* text) noexcept {
 if(text==nullptr||endpoint==0U||response==0U||font_pid==0U)return false;
 constexpr uint64_t cache_base=sosos::desktop::kFontCacheBase;
 constexpr uint64_t read_only=sosos::vmm::kUser|sosos::vmm::kNoExecute;
 int64_t cursor=x;const int64_t baseline=static_cast<int64_t>(y)+20;
 for(uint32_t i=0U;text[i]!='\0'&&i<96U;++i){
  const uint32_t request_id=g_font_request_ids.take();
  sosos::font::LookupRequest request{};
  request.header={sosos::service::kProtocolVersion,sosos::font::kServiceId,
   static_cast<uint16_t>(sosos::font::Operation::Lookup),request_id,
   static_cast<uint32_t>(sizeof(request)-sizeof(request.header)),0};
  request.response_endpoint=response;request.codepoint=static_cast<uint8_t>(text[i]);
  if(i==0U&&!g_font_first_lookup_logged){diagnostic("SOSOS: DEBUG: Display sending first Font Service lookup\n");g_font_first_lookup_logged=true;}
  if(!send_font_message(endpoint,request)){diagnostic("SOSOS: WARN: Font Service request queue unavailable\n");return false;}
  sosos::font::GlyphReply glyph{};bool received_glyph=false;
  // A blocking timed receive yields the CPU to the Font Service instead of
  // spinning in Ring 3 and starving the service that must answer this request.
  for(uint32_t attempt=0U;attempt<8U;++attempt){
   const auto received=sosos::user::ipc_receive_timed(response,&glyph,sizeof(glyph),100U);
   if(!received.ok())break;
   if(received.value==static_cast<int64_t>(sizeof(glyph))&&
      glyph.header.service==sosos::font::kServiceId&&
      glyph.header.operation==static_cast<uint16_t>(sosos::font::Operation::Lookup)&&
      glyph.header.request_id==request_id){received_glyph=true;break;}
   // Discard a stale reply and wait for the matching request ID.
  }
  if(!received_glyph){diagnostic("SOSOS: WARN: Font Service lookup timed out; using fallback glyphs\n");return false;}
  if(glyph.header.status!=0){diagnostic("SOSOS: DEBUG: Font Service rejected glyph lookup\n");return false;}
  const auto release_reference=[&]() noexcept -> bool {
   if(glyph.slot>=32U)return false;
   sosos::font::LookupRequest release{};
   release.header={sosos::service::kProtocolVersion,sosos::font::kServiceId,
    static_cast<uint16_t>(sosos::font::Operation::Release),request_id,
    static_cast<uint32_t>(sizeof(release)-sizeof(release.header)),0};
   release.codepoint=glyph.slot;
   for(uint32_t attempt=0U;attempt<4U;++attempt){
    if(send_font_message(endpoint,release))return true;
    (void)sosos::user::yield();
   }
   diagnostic("SOSOS: WARN: Font Service lease release could not be queued\n");
   return false;
  };
  if(glyph.codepoint!=request.codepoint){(void)release_reference();diagnostic("SOSOS: DEBUG: Font Service codepoint mismatch\n");return false;}
  if(glyph.shared_handle==0U||glyph.width>32U||glyph.height>32U||glyph.stride==0U||
     glyph.stride>16U||glyph.advance>64U||glyph.slot>=32U||
     static_cast<uint32_t>(glyph.stride)*glyph.height>512U||
     glyph.bitmap_offset>16384U||static_cast<uint32_t>(glyph.stride)*glyph.height>16384U-glyph.bitmap_offset){
   (void)release_reference();return false;
  }
  sosos::user_abi::SharedInfo info{};
  if(!sosos::user::shared_info(glyph.shared_handle,&info).ok()||info.owner_pid!=font_pid||info.page_count!=4U){
   (void)release_reference();diagnostic("SOSOS: DEBUG: Font shared-info validation failed\n");return false;
  }
  if(info.mapping_base==0U){
   if(!sosos::user::shared_map(glyph.shared_handle,0U,cache_base,read_only).ok()||
      !sosos::user::shared_info(glyph.shared_handle,&info).ok()){
    (void)release_reference();diagnostic("SOSOS: DEBUG: Font shared-cache mapping failed\n");return false;
   }
  }
  if(info.mapping_base!=cache_base){(void)release_reference();diagnostic("SOSOS: DEBUG: Font cache base mismatch\n");return false;}
  if(!sosos::user::shared_pin(glyph.shared_handle).ok()){
   (void)release_reference();diagnostic("SOSOS: DEBUG: Font cache pin failed\n");return false;
  }
  const auto* bitmap=reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(cache_base+glyph.bitmap_offset));
  for(uint32_t gy=0U;gy<glyph.height;++gy)for(uint32_t gx=0U;gx<glyph.width;++gx){
   const uint8_t packed=bitmap[gy*glyph.stride+gx/2U];
   const uint8_t alpha=(gx&1U)!=0U?static_cast<uint8_t>(packed&0x0FU):static_cast<uint8_t>(packed>>4U);
   if(alpha==0U)continue;
   const int64_t px=cursor+glyph.x_offset+gx,py=baseline+glyph.y_offset+gy;
   if(px<0||py<0||px>=target.width||py>=target.height)continue;
   const uint64_t index=static_cast<uint64_t>(py)*target.stride+static_cast<uint64_t>(px);
   const uint32_t a=static_cast<uint32_t>(alpha)*17U;
   const uint32_t src=(a<<24U)|(0xEFU<<16U)|(0xF3U<<8U)|0xFAU;
   target.pixels[index]=sosos::render::blend_argb(target.pixels[index],src);
  }
  const bool unpinned=sosos::user::shared_unpin(glyph.shared_handle).ok();
  const bool released=release_reference();
  if(!unpinned||!released)return false;
  cursor+=glyph.advance;
 }
 return true;
}

void diagnostic(const char* text) noexcept {
 uint32_t length=0U;while(text[length]!='\0')++length;
 (void)sosos::user::console_write(text,length);
}
bool reply(uint64_t endpoint,uint16_t operation,uint32_t request_id,int32_t status,
           uint32_t slot,uint64_t base) noexcept {
 if(endpoint==0U)return false;
 const sosos::desktop::DisplayReply response{
  {sosos::service::kProtocolVersion,static_cast<uint16_t>(sosos::service::Service::Display),
   operation,request_id,static_cast<uint32_t>(sizeof(sosos::desktop::DisplayReply)-sizeof(sosos::service::MessageHeader)),status},
  status,slot,base};
 return sosos::user::ipc_send(endpoint,&response,static_cast<uint32_t>(sizeof(response))).ok();
}
int64_t send_hello(uint64_t manager) noexcept {
 sosos::service::MessageHeader hello{sosos::service::kProtocolVersion,
  static_cast<uint16_t>(sosos::service::Service::Display),
  static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
 int64_t last_error=-1;
 for(uint32_t attempt=0U;attempt<100000U;++attempt){
  const auto sent=sosos::user::ipc_send_timed(manager,&hello,static_cast<uint32_t>(sizeof(hello)),0U);
  if(sent.ok())return 1;
  last_error=sent.value;
  if(sent.value!=-4)return last_error;
  (void)sosos::user::yield();
 }
 return last_error;
}
}
extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
 if(argc<8U)return 20;
 const uint64_t manager=parse_handle(argv[1]),requests=parse_handle(argv[2]);
 const uint64_t font_endpoint=parse_handle(argv[4]);
 const uint32_t font_pid=static_cast<uint32_t>(parse_handle(argv[5]));
 const uint64_t bind_endpoint=parse_handle(argv[6]);
 const uint32_t init_pid=static_cast<uint32_t>(parse_handle(argv[7]));
 if(manager==0U||requests==0U||font_endpoint==0U||font_pid==0U||
    bind_endpoint==0U||init_pid==0U)return 21;
 const auto font_response_result=sosos::user::endpoint_create();
 if(!font_response_result.ok()||font_response_result.value==0)return 21;
 const uint64_t font_response=static_cast<uint64_t>(font_response_result.value);
 if(!sosos::user::ipc_transfer(font_response,font_pid,1U).ok())return 21;
 sosos::user_abi::DisplayInfo info{};
 if(!sosos::user::display_info(&info).ok()||info.format!=1U||
    info.width<800U||info.height<600U||info.width>1920U||info.height>1080U||
    info.stride_pixels<info.width)return 22;
 const uint64_t canvas_pixels=static_cast<uint64_t>(info.stride_pixels)*info.height;
 const uint32_t canvas_pages=pages_for(canvas_pixels);
 if(canvas_pages==0U)return 23;
 const auto canvas_object=sosos::user::shared_create(canvas_pages);
 if(!canvas_object.ok()||canvas_object.value==0)return 24;
 const uint64_t canvas_handle=static_cast<uint64_t>(canvas_object.value);
 if(!sosos::user::shared_map(canvas_handle,0U,kCanvasBase,kCanvasPermissions).ok()){
  (void)sosos::user::shared_revoke(canvas_handle);return 25;
 }
 auto* pixels=reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(kCanvasBase));
 sosos::render::Surface canvas{pixels,static_cast<uint64_t>(canvas_pages)*1024ULL,
  info.width,info.height,info.stride_pixels};
 sosos::display::Server<sosos::desktop::kMaxClients> server;
 ClientSlot slots[sosos::desktop::kMaxClients]{};
 sosos::service::StackingOrder<sosos::desktop::kMaxClients> stacking;
 auto sweep_dead_clients=[&]() noexcept -> bool {
  bool changed=false;
  for(uint32_t i=0U;i<sosos::desktop::kMaxClients;++i){
   if(!slots[i].reserved)continue;
   const auto alive=sosos::user::process_alive(slots[i].owner_pid);
   if(!alive.ok()||alive.value!=0)continue;
   if(slots[i].attached)(void)server.destroy(slots[i].owner_pid,slots[i].surface);
   (void)stacking.release(i+1U);slots[i]={};changed=true;
  }
  return changed;
 };
 auto redraw=[&]() noexcept -> bool {
  (void)sweep_dead_clients();
  for(uint32_t i=0U;i<sosos::desktop::kMaxClients;++i){
   if(slots[i].attached){
    sosos::user_abi::SharedInfo shared{};
    if(!sosos::user::shared_info(slots[i].shared_handle,&shared).ok()){
     (void)server.destroy(slots[i].owner_pid,slots[i].surface);(void)stacking.release(i+1U);slots[i]={};
    }
   }
  }
  uint32_t pinned_slots[sosos::desktop::kMaxClients]{};uint32_t pin_count=0U;
  for(uint32_t i=0U;i<sosos::desktop::kMaxClients;++i){
   if(!slots[i].attached)continue;
   if(!sosos::user::shared_pin(slots[i].shared_handle).ok()){
    while(pin_count!=0U){--pin_count;(void)sosos::user::shared_unpin(slots[pinned_slots[pin_count]].shared_handle);}
    return false;
   }
   pinned_slots[pin_count++]=i;
  }
  const bool composed=server.compose_incremental(canvas,0xFF141926U);
  bool unpinned=true;
  while(pin_count!=0U){--pin_count;if(!sosos::user::shared_unpin(slots[pinned_slots[pin_count]].shared_handle).ok())unpinned=false;}
  if(!composed||!unpinned)return false;
  // The desktop panel is a compositor-owned overlay, repainted independently
  // of client damage so it remains stable when windows overlap its region.
  if(!sosos::render::fill_rect(canvas,{0,0,info.width,42U},0xFF1F2738U)||
     !sosos::render::fill_rect(canvas,{0,0,5U,info.height},0xFF7497FFU))return false;
  if(!font_text(canvas,font_endpoint,font_response,font_pid,24,14,"SOSOS DISPLAY SERVICE")){
   diagnostic("SOSOS: WARN: Font Service unavailable; using bounded ASCII fallback\n");
   if(!sosos::render::draw_text(canvas,24,14,"SOSOS DISPLAY SERVICE",0xFFFFFFFFU))return false;
  }
  if(server.last_full_damage())
   return sosos::user::display_present(canvas.pixels,canvas.width,canvas.height,canvas.stride).ok();
  for(uint32_t region=0U;region<server.last_damage_count();++region){
   const sosos::render::Rect* damage=server.last_damage_region(region);
   if(damage==nullptr||!sosos::user::display_present_rect(canvas.pixels,
       static_cast<uint32_t>(damage->x),static_cast<uint32_t>(damage->y),
       damage->width,damage->height,canvas.stride).ok())return false;
  }
  return true;
 };
 if(!redraw())return 26;
 const int64_t hello_status=send_hello(manager);if(hello_status!=1)return hello_status;
 sosos::desktop::WindowManagerBind binding{};uint32_t binder_pid=0U;
 const auto bind_received=sosos::user::ipc_receive_from(bind_endpoint,&binding,
  static_cast<uint32_t>(sizeof(binding)),&binder_pid);
 if(!bind_received.ok()||bind_received.value!=static_cast<int64_t>(sizeof(binding))||
    !sosos::desktop::valid_window_manager_bind(binding,
     static_cast<uint16_t>(sosos::service::Service::Display),init_pid,binder_pid))return 27;
 const uint32_t window_manager_pid=binding.manager_pid;
 diagnostic("SOSOS: PASS: Display authenticated exclusive Window Manager capability from Init\n");
 diagnostic("SOSOS: PASS: Ring 3 Display Service initialized with dynamic shared-surface IPC\n");
 bool liveness_checked=false;
 for(;;){
  alignas(8) uint8_t packet[64U]{};
  uint32_t sender=0U;
  const auto received=sosos::user::ipc_receive_from(requests,packet,static_cast<uint32_t>(sizeof(packet)),&sender,1000U);
  if(!received.ok()){if(sweep_dead_clients())(void)redraw();continue;}
  if(sender!=window_manager_pid)continue;
  if(received.value<static_cast<int64_t>(sizeof(sosos::service::MessageHeader)))continue;
  const auto* header=reinterpret_cast<const sosos::service::MessageHeader*>(packet);
  if(header->version!=sosos::service::kProtocolVersion||
     header->service!=static_cast<uint16_t>(sosos::service::Service::Display)||header->status!=0||header->request_id==0U||
     static_cast<uint64_t>(header->payload_bytes)+sizeof(*header)!=static_cast<uint64_t>(received.value))continue;
  if(header->operation==static_cast<uint16_t>(sosos::desktop::DisplayOperation::Reserve)&&
     received.value==static_cast<int64_t>(sizeof(sosos::desktop::DisplayReserve))){
   sosos::desktop::DisplayReserve request{};for(uint32_t i=0U;i<sizeof(request);++i)reinterpret_cast<uint8_t*>(&request)[i]=packet[i];
   const uint64_t requested_pixels=static_cast<uint64_t>(request.stride)*request.height;
   const uint64_t bytes=requested_pixels*sizeof(uint32_t);
   const uint32_t required_pages=pages_for(requested_pixels);
   uint32_t slot=0U;while(slot<sosos::desktop::kMaxClients&&slots[slot].reserved)++slot;
   const auto owner_alive=sosos::user::process_alive(sender);
   const bool alive=owner_alive.ok()&&owner_alive.value==1;
   if(alive&&!liveness_checked){
    diagnostic("SOSOS: PASS: Display-only process liveness capability initialized\n");liveness_checked=true;
   }
   const bool valid=alive&&sender!=0U&&request.response_endpoint!=0U&&request.width!=0U&&request.height!=0U&&
    request.width<=1920U&&request.height<=1080U&&request.stride>=request.width&&
    bytes<=sosos::desktop::kSurfaceStrideBytes&&required_pages!=0U&&
    request.x>=-1920&&request.x<=1920&&request.y>=-1080&&request.y<=1080&&slot<sosos::desktop::kMaxClients;
   if(!valid){(void)reply(request.response_endpoint,header->operation,header->request_id,-1,UINT32_MAX,0U);continue;}
   const uint64_t base=sosos::desktop::surface_base(slot);
   // Client-supplied z_order is deliberately ignored. The Display Service
   // assigns stacking priority only when the surface is actually attached.
   slots[slot]={true,false,0U,sender,request.width,request.height,request.stride,required_pages,request.x,request.y,0U,base,0U,{}};
   if(!reply(request.response_endpoint,header->operation,header->request_id,0,slot,base))slots[slot]={};
   continue;
  }
  if(header->operation==static_cast<uint16_t>(sosos::desktop::DisplayOperation::Attach)&&
     received.value==static_cast<int64_t>(sizeof(sosos::desktop::DisplayAttach))){
   sosos::desktop::DisplayAttach request{};for(uint32_t i=0U;i<sizeof(request);++i)reinterpret_cast<uint8_t*>(&request)[i]=packet[i];
   const bool slot_index_valid=request.slot<sosos::desktop::kMaxClients;
   if(!slot_index_valid){(void)reply(request.response_endpoint,header->operation,header->request_id,-1,request.slot,0U);continue;}
   ClientSlot& slot=slots[request.slot];
   const uint64_t required=static_cast<uint64_t>(request.stride)*request.height*sizeof(uint32_t);
   const bool slot_valid=slot.reserved&&!slot.attached&&slot.owner_pid==sender&&
    request.mapping_base==slot.mapping_base&&request.width==slot.width&&request.height==slot.height&&
    request.stride==slot.stride&&request.shared_handle!=0U;
   if(!slot_valid){(void)reply(request.response_endpoint,header->operation,header->request_id,-2,request.slot,0U);continue;}

   // Check the grant owner and allocation size before mapping at the reserved VA.
   sosos::user_abi::SharedInfo shared{};
   const bool metadata_valid=sosos::user::shared_info(request.shared_handle,&shared).ok()&&
    shared.owner_pid==sender&&shared.page_count==slot.pages&&
    static_cast<uint64_t>(shared.page_count)*4096ULL>=required&&shared.mapping_base==0U;
   if(!metadata_valid){(void)reply(request.response_endpoint,header->operation,header->request_id,-2,request.slot,0U);continue;}
   if(!sosos::user::shared_map(request.shared_handle,0U,slot.mapping_base,kClientPermissions).ok()||
      !sosos::user::shared_info(request.shared_handle,&shared).ok()||
      shared.owner_pid!=sender||shared.mapping_base!=slot.mapping_base||
      static_cast<uint64_t>(shared.page_count)*4096ULL<required){
    (void)reply(request.response_endpoint,header->operation,header->request_id,-2,request.slot,0U);continue;
   }

   const sosos::render::Surface surface{reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(slot.mapping_base)),
    static_cast<uint64_t>(shared.page_count)*1024ULL,slot.width,slot.height,slot.stride};
   uint32_t service_z_order=0U;
   if(!stacking.acquire(request.slot+1U,&service_z_order)){
    (void)reply(request.response_endpoint,header->operation,header->request_id,-3,request.slot,0U);continue;
   }
   slot.z_order=service_z_order;
   sosos::display::Handle handle{};
   const bool registered=server.create(sender,surface,&handle);
   const bool configured=registered&&server.set_position(sender,handle,slot.x,slot.y)&&
    server.set_z_order(sender,handle,slot.z_order)&&
    server.damage(sender,handle,{0,0,slot.width,slot.height});
   if(!configured){
    if(registered)(void)server.destroy(sender,handle);
    (void)stacking.release(request.slot+1U);slot.z_order=0U;
    (void)reply(request.response_endpoint,header->operation,header->request_id,-3,request.slot,0U);continue;
   }
   slot.attached=true;slot.pages=shared.page_count;slot.shared_handle=request.shared_handle;slot.surface=handle;
   if(!redraw()){
    (void)server.destroy(sender,handle);(void)stacking.release(request.slot+1U);slot={};(void)redraw();
    (void)reply(request.response_endpoint,header->operation,header->request_id,-4,request.slot,0U);continue;
   }
   if(!reply(request.response_endpoint,header->operation,header->request_id,0,request.slot,slot.mapping_base)){
    // Never leave an attached surface behind when its owner cannot receive
    // the Attach acknowledgement; the WM will roll back its shared object.
    (void)server.destroy(sender,handle);
    (void)stacking.release(request.slot+1U);
    slot={};
    (void)redraw();
   }
   continue;
  }
  if(header->operation==static_cast<uint16_t>(sosos::desktop::DisplayOperation::Move)&&
     received.value==static_cast<int64_t>(sizeof(sosos::desktop::DisplayControl))){
   sosos::desktop::DisplayControl request{};for(uint32_t i=0U;i<sizeof(request);++i)reinterpret_cast<uint8_t*>(&request)[i]=packet[i];
   const bool valid=request.slot<sosos::desktop::kMaxClients&&slots[request.slot].reserved&&
    slots[request.slot].attached&&slots[request.slot].owner_pid==sender;
   const bool moved=valid&&server.set_position(sender,slots[request.slot].surface,request.x,request.y)&&
    server.damage(sender,slots[request.slot].surface,{0,0,slots[request.slot].width,slots[request.slot].height});
   // Move requests may change geometry, never stacking priority.
   if(moved){slots[request.slot].x=request.x;slots[request.slot].y=request.y;}
   const bool presented=moved&&redraw();
   (void)reply(request.response_endpoint,header->operation,header->request_id,presented?0:-1,request.slot,0U);
   continue;
  }
  if(header->operation==static_cast<uint16_t>(sosos::desktop::DisplayOperation::Raise)&&
     received.value==static_cast<int64_t>(sizeof(sosos::desktop::DisplayControl))){
   sosos::desktop::DisplayControl request{};
   for(uint32_t i=0U;i<sizeof(request);++i)
    reinterpret_cast<uint8_t*>(&request)[i]=packet[i];
   const bool valid=request.slot<sosos::desktop::kMaxClients&&
    slots[request.slot].reserved&&slots[request.slot].attached&&
    slots[request.slot].owner_pid==sender;
   uint32_t next_order=0U;
   const bool raised=valid&&stacking.raise(request.slot+1U,&next_order)&&
    server.set_z_order(sender,slots[request.slot].surface,next_order);
   if(raised)slots[request.slot].z_order=next_order;
   const bool presented=raised&&redraw();
   (void)reply(request.response_endpoint,header->operation,
    header->request_id,presented?0:-1,request.slot,0U);
   continue;
  }
  if((header->operation==static_cast<uint16_t>(sosos::desktop::DisplayOperation::Damage)||
      header->operation==static_cast<uint16_t>(sosos::desktop::DisplayOperation::Detach)||
      header->operation==static_cast<uint16_t>(sosos::desktop::DisplayOperation::Cancel))&&
     received.value==static_cast<int64_t>(sizeof(sosos::desktop::DisplayControl))){
   sosos::desktop::DisplayControl request{};for(uint32_t i=0U;i<sizeof(request);++i)reinterpret_cast<uint8_t*>(&request)[i]=packet[i];
   const bool slot_index_valid=request.slot<sosos::desktop::kMaxClients;
   const bool slot_owned=slot_index_valid&&slots[request.slot].reserved&&
    slots[request.slot].owner_pid==sender;
   const bool slot_empty=slot_index_valid&&!slots[request.slot].reserved;
   const bool attached=slot_owned&&slots[request.slot].attached;
   const bool unattached=slot_owned&&!slots[request.slot].attached;
   bool done=false;
   if(attached&&header->operation==static_cast<uint16_t>(sosos::desktop::DisplayOperation::Damage))
    done=server.damage(sender,slots[request.slot].surface,{0,0,slots[request.slot].width,slots[request.slot].height})&&redraw();
   // Detach and Cancel are deliberately idempotent across all three
   // states. In particular, Cancel must also undo an Attach whose reply was
   // delayed or lost; otherwise the WM could revoke the backing pages while
   // the compositor still holds a live surface pointer.
   if(header->operation==static_cast<uint16_t>(sosos::desktop::DisplayOperation::Detach)||
      header->operation==static_cast<uint16_t>(sosos::desktop::DisplayOperation::Cancel)){
    if(attached){
     done=server.destroy(sender,slots[request.slot].surface);
     if(done){
      (void)stacking.release(request.slot+1U);
      slots[request.slot]={};
      (void)redraw();
     }
    }else if(unattached){
     slots[request.slot]={};
     done=true;
    }else if(slot_empty)done=true;
   }
   (void)reply(request.response_endpoint,header->operation,header->request_id,done?0:-1,request.slot,0U);
  }
 }
}

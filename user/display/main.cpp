#include "sosos/runtime.hpp"
#include "sosos/service_protocol.hpp"
#include "sosos/software_renderer.hpp"
#include "sosos/display_service.hpp"
#include "sosos/vmm_paging.hpp"
#include <stdint.h>

namespace {
constexpr uint64_t kCanvasBase=64ULL*1024ULL*1024ULL*1024ULL+64ULL*1024ULL*1024ULL;
constexpr uint64_t kWindowBase=kCanvasBase+16ULL*1024ULL*1024ULL;
constexpr uint64_t kPermissions=sosos::vmm::kUser|sosos::vmm::kWritable|sosos::vmm::kNoExecute;

uint32_t pages_for(uint64_t pixels) noexcept {
    if(pixels==0U||pixels>1920ULL*1080ULL)return 0U;
    const uint64_t bytes=pixels*sizeof(uint32_t);
    const uint64_t pages=(bytes+4095ULL)/4096ULL;
    return pages>2048ULL?0U:static_cast<uint32_t>(pages);
}
void diagnostic(const char* text) noexcept {
    uint32_t length=0U;while(text[length]!='\0')++length;
    (void)sosos::user::console_write(text,length);
}
bool send_hello(uint64_t manager) noexcept {
    const sosos::service::MessageHeader hello{sosos::service::kProtocolVersion,
        static_cast<uint16_t>(sosos::service::Service::Display),
        static_cast<uint16_t>(sosos::service::Operation::Hello),1U,0U,0};
    for(uint32_t attempt=0U;attempt<100000U;++attempt){
        if(sosos::user::ipc_send(manager,&hello,static_cast<uint32_t>(sizeof(hello))).ok())return true;
        (void)sosos::user::yield();
    }
    return false;
}
}

extern "C" int64_t user_main(uint64_t argc,const char* const* argv,const char* const*) noexcept {
    if(argc<2U)return 20;
    uint64_t manager=0U;
    for(uint32_t i=0U;argv[1][i]!='\0';++i){
        if(argv[1][i]<'0'||argv[1][i]>'9')return 21;
        const uint64_t digit=static_cast<uint64_t>(argv[1][i]-'0');
        if(manager>(UINT64_MAX-digit)/10U)return 21;
        manager=manager*10U+digit;
    }
    if(manager==0U)return 21;

    sosos::user_abi::DisplayInfo info{};
    if(!sosos::user::display_info(&info).ok()||info.format!=1U||
       info.width<800U||info.height<600U||info.width>1920U||info.height>1080U||
       info.stride_pixels<info.width)return 22;
    const uint64_t canvas_pixels=static_cast<uint64_t>(info.stride_pixels)*info.height;
    const uint32_t canvas_pages=pages_for(canvas_pixels);
    const uint32_t window_width=info.width*3U/4U;
    const uint32_t window_height=info.height*3U/5U;
    const uint32_t window_pages=pages_for(static_cast<uint64_t>(window_width)*window_height);
    if(canvas_pages==0U||window_pages==0U)return 23;

    const auto canvas_object=sosos::user::shared_create(canvas_pages);
    if(!canvas_object.ok()||canvas_object.value==0)return 24;
    const uint64_t canvas_handle=static_cast<uint64_t>(canvas_object.value);
    const auto window_object=sosos::user::shared_create(window_pages);
    if(!window_object.ok()||window_object.value==0){
        (void)sosos::user::shared_revoke(canvas_handle);return 25;
    }
    const uint64_t window_handle=static_cast<uint64_t>(window_object.value);
    if(!sosos::user::shared_map(canvas_handle,0U,kCanvasBase,kPermissions).ok()||
       !sosos::user::shared_map(window_handle,0U,kWindowBase,kPermissions).ok()){
        (void)sosos::user::shared_revoke(window_handle);
        (void)sosos::user::shared_revoke(canvas_handle);return 26;
    }

    auto* canvas_pixels_ptr=reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(kCanvasBase));
    auto* window_pixels_ptr=reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(kWindowBase));
    sosos::render::Surface canvas{canvas_pixels_ptr,static_cast<uint64_t>(canvas_pages)*1024ULL,
        info.width,info.height,info.stride_pixels};
    sosos::render::Surface window{window_pixels_ptr,static_cast<uint64_t>(window_pages)*1024ULL,
        window_width,window_height,window_width};
    const uint32_t background=0xFF141926U,panel=0xFF1F2738U,light=0xFF2C374CU;
    const uint32_t accent=0xFF7497FFU,white=0xFFEFF3FAU,muted=0xFFA3B1C7U,dark=0xFF0E131EU;
    if(!sosos::render::fill_rect(canvas,{0,0,info.width,info.height},background)||
       !sosos::render::fill_rect(canvas,{0,0,info.width,42U},panel)||
       !sosos::render::fill_rect(canvas,{0,0,5U,info.height},accent)||
       !sosos::render::fill_rect(window,{0,0,window_width,window_height},panel)||
       !sosos::render::fill_rect(window,{0,0,window_width,38U},light)||
       !sosos::render::fill_rect(window,{0,0,4U,window_height},accent)){
        (void)sosos::user::shared_revoke(window_handle);
        (void)sosos::user::shared_revoke(canvas_handle);return 27;
    }
    (void)sosos::render::draw_text(canvas,24,14,"SOSOS DISPLAY SERVICE",white,1U);
    (void)sosos::render::draw_text(canvas,static_cast<int32_t>(info.width)-190,16,"M21 / RING 3",muted,1U);
    (void)sosos::render::fill_rect(window,{8,46,window_width-16U,window_height-54U},dark);
    (void)sosos::render::draw_text(window,20,13,"DISPLAY SERVICE ONLINE",white,2U);
    (void)sosos::render::draw_text(window,28,82,"SHARED SURFACE COMPOSITION",white,1U);
    (void)sosos::render::draw_text(window,28,108,"KERNEL-MEDIATED PRESENT",muted,1U);
    (void)sosos::render::draw_text(window,28,134,"NO USER FRAMEBUFFER MAPPING",accent,1U);

    const auto self=sosos::user::process_self_id();
    if(!self.ok()||self.value<=0||self.value>UINT32_MAX){
        (void)sosos::user::shared_revoke(window_handle);
        (void)sosos::user::shared_revoke(canvas_handle);return 28;
    }
    sosos::display::Server<4U> server;
    sosos::display::Handle window_surface{};
    if(!server.create(static_cast<uint32_t>(self.value),window,&window_surface)||
       !server.set_z_order(static_cast<uint32_t>(self.value),window_surface,10U)||
       !server.set_position(static_cast<uint32_t>(self.value),window_surface,
          static_cast<int32_t>((info.width-window_width)/2U),
          static_cast<int32_t>((info.height-window_height)/2U))||
       !server.damage(static_cast<uint32_t>(self.value),window_surface,
          {0,0,window_width,window_height})||
       !server.compose(canvas)||
       !sosos::user::display_present(canvas.pixels,canvas.width,canvas.height,canvas.stride).ok()){
        (void)sosos::user::shared_revoke(window_handle);
        (void)sosos::user::shared_revoke(canvas_handle);return 29;
    }
    if(!send_hello(manager))return 30;
    diagnostic("SOSOS: PASS: supervised Ring 3 Display Service composed shared surfaces and presented through the kernel capability path\n");
    for(;;)(void)sosos::user::yield();
}

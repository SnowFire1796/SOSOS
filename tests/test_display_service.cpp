#include "sosos/display_service.hpp"
#include <cassert>
#include <cstdint>

namespace {
bool incremental_stress_regression() {
    constexpr uint32_t kClients=3U,kSurfaceWidth=8U,kSurfaceHeight=8U;
    constexpr uint32_t kTargetWidth=24U,kTargetHeight=16U;
    constexpr uint32_t kBackground=0xFF18202CU;
    uint32_t pixels[kClients][kSurfaceWidth*kSurfaceHeight]{};
    sosos::render::Surface surfaces[kClients]{};
    for(uint32_t i=0U;i<kClients;++i)
        surfaces[i]={pixels[i],kSurfaceWidth*kSurfaceHeight,kSurfaceWidth,kSurfaceHeight,kSurfaceWidth};
    uint32_t incremental_pixels[kTargetWidth*kTargetHeight]{};
    uint32_t reference_pixels[kTargetWidth*kTargetHeight]{};
    sosos::render::Surface incremental_target{incremental_pixels,kTargetWidth*kTargetHeight,
        kTargetWidth,kTargetHeight,kTargetWidth};
    sosos::render::Surface reference_target{reference_pixels,kTargetWidth*kTargetHeight,
        kTargetWidth,kTargetHeight,kTargetWidth};
    sosos::display::Server<kClients> server;
    sosos::display::Handle handles[kClients]{};
    bool active[kClients]{};
    uint32_t state=0xC001D00DU;
    auto next=[&]() noexcept -> uint32_t {
        state=state*1664525U+1013904223U;
        return state;
    };
    auto compare_frames=[&]() noexcept -> bool {
        if(!server.compose_incremental(incremental_target,kBackground))return false;
        for(uint32_t i=0U;i<kTargetWidth*kTargetHeight;++i)reference_pixels[i]=kBackground;
        if(!server.compose(reference_target))return false;
        for(uint32_t i=0U;i<kTargetWidth*kTargetHeight;++i)
            if(incremental_pixels[i]!=reference_pixels[i])return false;
        return true;
    };
    for(uint32_t step=0U;step<1200U;++step){
        const uint32_t slot=next()%kClients;
        const uint32_t operation=next()%5U;
        if(!active[slot]){
            if(operation==0U||step<kClients){
                if(!server.create(100U+slot,surfaces[slot],&handles[slot]))return false;
                active[slot]=true;
                const int32_t x=static_cast<int32_t>(next()%25U)-4;
                const int32_t y=static_cast<int32_t>(next()%17U)-4;
                if(!server.set_position(100U+slot,handles[slot],x,y)||
                   !server.set_z_order(100U+slot,handles[slot],next()%16U))return false;
            }
        }else if(operation==0U){
            if(!server.destroy(100U+slot,handles[slot]))return false;
            active[slot]=false;
        }else if(operation==1U){
            const int32_t x=static_cast<int32_t>(next()%25U)-4;
            const int32_t y=static_cast<int32_t>(next()%17U)-4;
            if(!server.set_position(100U+slot,handles[slot],x,y))return false;
        }else if(operation==2U){
            if(!server.set_z_order(100U+slot,handles[slot],next()%16U))return false;
        }else{
            const uint32_t x=next()%kSurfaceWidth,y=next()%kSurfaceHeight;
            pixels[slot][y*kSurfaceWidth+x]=0xFF000000U|(next()&0x00FFFFFFU);
            if(!server.damage(100U+slot,handles[slot],
                {static_cast<int32_t>(x),static_cast<int32_t>(y),1U,1U}))return false;
        }
        if(!compare_frames())return false;
    }
    return true;
}
}
int main() {
    uint32_t a[16]={},b[16]={},out[16]={};
    sosos::render::Surface sa{a,16,4,4,4}, sb{b,16,4,4,4}, target{out,16,4,4,4};
    sosos::display::Server<2> server;
    sosos::display::Handle ha{},hb{};
    assert(server.create(10,sa,&ha)); assert(server.create(11,sb,&hb));
    assert(!server.damage(11,ha,{0,0,1,1}));
    assert(server.damage(10,ha,{0,0,4,4}));
    assert(server.set_z_order(10,ha,1)); assert(server.set_z_order(11,hb,2));
    for(auto& p:a)p=0xFFFF0000U;
    for(auto& p:b)p=0x800000FFU;
    assert(server.compose(target)); assert(out[0]==sosos::render::blend_argb(0xFFFF0000U,0x800000FFU));
    assert(!server.set_position(11,ha,0,0));
    assert(!server.set_position(10,ha,3000,0));
    assert(server.set_position(11,hb,1,0));
    for(auto& p:out)p=0xFF000000U;
    assert(server.compose(target));
    assert(out[0]==0xFFFF0000U);
    assert(out[1]==sosos::render::blend_argb(0xFFFF0000U,0x800000FFU));
    assert(server.set_position(10,ha,-1,1));
    assert(server.set_position(11,hb,-1,1));
    for(auto& p:out)p=0xFF000000U;
    assert(server.compose(target));
    assert(out[0]==0xFF000000U);
    assert(out[4]==sosos::render::blend_argb(0xFFFF0000U,0x800000FFU));
    assert(out[5]==sosos::render::blend_argb(0xFFFF0000U,0x800000FFU));
    assert(!server.destroy(11,ha)); assert(server.destroy(10,ha));
    assert(server.inspect(ha)==nullptr); assert(!server.damage(10,ha,{0,0,1,1}));
    assert(server.revoke_owner(11)); assert(server.inspect(hb)==nullptr);
    assert(!server.revoke_owner(11));
    uint32_t inc_pixels[16U]{},inc_target_pixels[16U]{};
    sosos::render::Surface inc_surface{inc_pixels,16U,4U,4U,4U};
    sosos::render::Surface inc_target{inc_target_pixels,16U,4U,4U,4U};
    sosos::display::Server<2U> incremental;
    sosos::display::Handle inc_handle{};
    assert(incremental.create(22U,inc_surface,&inc_handle));
    for(uint32_t& pixel:inc_pixels)pixel=0xFFFF0000U;
    assert(incremental.compose_incremental(inc_target,0xFF000000U));
    assert(inc_target_pixels[0]==0xFFFF0000U);
    inc_pixels[5U]=0xFF00FF00U;
    assert(incremental.damage(22U,inc_handle,{1,1,1U,1U}));
    assert(incremental.compose_incremental(inc_target,0xFF000000U));
    assert(inc_target_pixels[5U]==0xFF00FF00U&&inc_target_pixels[0]==0xFFFF0000U);
    assert(incremental.set_position(22U,inc_handle,2,0));
    assert(incremental.compose_incremental(inc_target,0xFF000000U));
    assert(inc_target_pixels[0]==0xFF000000U&&inc_target_pixels[2U]==0xFFFF0000U);
    assert(incremental.destroy(22U,inc_handle));
    assert(incremental.compose_incremental(inc_target,0xFF000000U));
    assert(inc_target_pixels[2U]==0xFF000000U);
    assert(incremental_stress_regression());
    return 0;
}

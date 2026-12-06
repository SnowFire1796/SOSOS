#include "sosos/display_service.hpp"
#include <cassert>
#include <cstdint>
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
    return 0;
}

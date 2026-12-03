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
    return 0;
}

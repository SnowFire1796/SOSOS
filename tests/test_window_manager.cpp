#include "sosos/window_manager.hpp"
#include <cassert>
int main() {
    using namespace sosos::desktop;
    Manager m{};initialize(&m,4);
    uint32_t a=0,b=0;
    assert(create(&m,10,100,{20,30,400,300},&a));
    assert(create(&m,11,101,{80,70,300,200},&b));
    assert(hit_test(m,100,100)==b);
    assert(!move(&m,11,a,40,50));
    assert(move(&m,10,a,40,50));
    assert(activate(&m,a));assert(hit_test(m,100,100)==a);
    const Rect desktop{0,0,1280,720};
    assert(snap(&m,11,b,Edge::Right,desktop));
    assert(find(&m,b)->state==WindowState::SnappedRight);
    assert(restore(&m,11,b));assert(find(&m,b)->bounds.x==80);
    assert(minimize(&m,10,a));assert(hit_test(m,100,100)==b);
    assert(switch_workspace(&m,1));assert(hit_test(m,100,100)==0);
    assert(set_workspace(&m,11,b,1));assert(switch_workspace(&m,1));
    assert(hit_test(m,100,100)==b);
    assert(close(&m,11,b));assert(find(&m,b)==nullptr);
    assert(!close(&m,11,b));assert(m.count==1);
    return 0;
}

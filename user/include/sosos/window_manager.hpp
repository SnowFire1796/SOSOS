#ifndef SOSOS_WINDOW_MANAGER_HPP
#define SOSOS_WINDOW_MANAGER_HPP
#include <stdint.h>
namespace sosos::desktop {
inline constexpr uint32_t kMaxWindows = 32U;
inline constexpr uint32_t kMaxWorkspaces = 8U;
enum class WindowState : uint8_t { Normal=0U, Minimized=1U, Maximized=2U, SnappedLeft=3U, SnappedRight=4U, Hidden=5U };
enum class Edge : uint8_t { Left=0U, Right=1U };
struct Rect { int32_t x; int32_t y; uint32_t width; uint32_t height; };
struct Window {
    uint32_t id;
    uint32_t owner_pid;
    uint32_t surface_id;
    uint32_t z_order;
    uint8_t workspace;
    WindowState state;
    uint8_t visible;
    uint8_t reserved;
    Rect bounds;
    Rect restore_bounds;
};
struct Manager {
    Window windows[kMaxWindows];
    uint32_t count;
    uint32_t active_id;
    uint32_t next_id;
    uint32_t next_z;
    uint8_t workspace;
    uint8_t workspace_count;
    uint16_t reserved;
};
constexpr bool valid_rect(const Rect& r) noexcept {
    return r.x >= 0 && r.y >= 0 && r.width >= 64U && r.height >= 48U &&
        static_cast<uint64_t>(static_cast<uint32_t>(r.x)) + r.width <= 0x7FFFFFFFULL &&
        static_cast<uint64_t>(static_cast<uint32_t>(r.y)) + r.height <= 0x7FFFFFFFULL;
}
inline void initialize(Manager* m, uint8_t workspaces = 4U) noexcept {
    if (m == nullptr) return;
    *m = {};
    m->next_id = 1U;
    m->next_z = 1U;
    m->workspace_count = workspaces == 0U ? 1U :
        (workspaces > kMaxWorkspaces ? static_cast<uint8_t>(kMaxWorkspaces) : workspaces);
}
inline Window* find(Manager* m, uint32_t id) noexcept {
    if (m == nullptr || id == 0U) return nullptr;
    for (uint32_t i=0U;i<m->count;++i) if (m->windows[i].id==id) return &m->windows[i];
    return nullptr;
}
inline bool create(Manager* m, uint32_t owner, uint32_t surface, Rect bounds,
                   uint32_t* id_out) noexcept {
    if (m == nullptr || id_out == nullptr || owner == 0U || surface == 0U ||
        !valid_rect(bounds) || m->count >= kMaxWindows || m->next_id == 0U ||
        m->workspace_count == 0U || m->workspace >= m->workspace_count) return false;
    const uint32_t id=m->next_id++;
    Window& w=m->windows[m->count++];
    w={id,owner,surface,m->next_z++,m->workspace,WindowState::Normal,1U,0U,bounds,bounds};
    m->active_id=id;*id_out=id;return true;
}
inline bool close(Manager* m,uint32_t caller,uint32_t id) noexcept {
    if(m==nullptr)return false;
    Window* w=find(m,id);if(w==nullptr||w->owner_pid!=caller)return false;
    const uint32_t index=static_cast<uint32_t>(w-m->windows);
    for(uint32_t i=index+1U;i<m->count;++i)m->windows[i-1U]=m->windows[i];
    --m->count;m->windows[m->count]={};
    if(m->active_id==id)m->active_id=0U;
    return true;
}
inline bool activate(Manager* m,uint32_t id) noexcept {
    Window* w=find(m,id);if(w==nullptr||w->workspace!=m->workspace||
       w->state==WindowState::Minimized||w->state==WindowState::Hidden)return false;
    w->z_order=m->next_z++;m->active_id=id;return true;
}
inline bool move(Manager* m,uint32_t caller,uint32_t id,int32_t x,int32_t y) noexcept {
    Window* w=find(m,id);if(w==nullptr||w->owner_pid!=caller||w->state!=WindowState::Normal)return false;
    Rect next=w->bounds;next.x=x;next.y=y;if(!valid_rect(next))return false;
    w->bounds=next;w->restore_bounds=next;return true;
}
inline bool resize(Manager* m,uint32_t caller,uint32_t id,uint32_t width,uint32_t height) noexcept {
    Window* w=find(m,id);if(w==nullptr||w->owner_pid!=caller||w->state!=WindowState::Normal)return false;
    Rect next=w->bounds;next.width=width;next.height=height;if(!valid_rect(next))return false;
    w->bounds=next;w->restore_bounds=next;return true;
}
inline bool minimize(Manager* m,uint32_t caller,uint32_t id) noexcept {
    Window* w=find(m,id);if(w==nullptr||w->owner_pid!=caller||w->state==WindowState::Minimized)return false;
    if(w->state==WindowState::Normal)w->restore_bounds=w->bounds;
    w->state=WindowState::Minimized;w->visible=0U;if(m->active_id==id)m->active_id=0U;return true;
}
inline bool restore(Manager* m,uint32_t caller,uint32_t id) noexcept {
    Window* w=find(m,id);if(w==nullptr||w->owner_pid!=caller||
       (w->state!=WindowState::Minimized&&w->state!=WindowState::Maximized&&
        w->state!=WindowState::SnappedLeft&&w->state!=WindowState::SnappedRight))return false;
    w->bounds=w->restore_bounds;w->state=WindowState::Normal;w->visible=1U;
    return activate(m,id);
}
inline bool maximize(Manager* m,uint32_t caller,uint32_t id,Rect desktop) noexcept {
    Window* w=find(m,id);if(w==nullptr||w->owner_pid!=caller||!valid_rect(desktop))return false;
    if(w->state==WindowState::Normal)w->restore_bounds=w->bounds;
    w->bounds=desktop;w->state=WindowState::Maximized;w->visible=1U;return activate(m,id);
}
inline bool snap(Manager* m,uint32_t caller,uint32_t id,Edge edge,Rect desktop) noexcept {
    Window* w=find(m,id);if(w==nullptr||w->owner_pid!=caller||!valid_rect(desktop))return false;
    if(w->state==WindowState::Normal)w->restore_bounds=w->bounds;
    const uint32_t half=desktop.width/2U;
    w->bounds={edge==Edge::Left?desktop.x:desktop.x+static_cast<int32_t>(half),
               desktop.y,edge==Edge::Left?half:desktop.width-half,desktop.height};
    if(!valid_rect(w->bounds))return false;
    w->state=edge==Edge::Left?WindowState::SnappedLeft:WindowState::SnappedRight;
    w->visible=1U;return activate(m,id);
}
inline bool switch_workspace(Manager* m,uint8_t workspace) noexcept {
    if(m==nullptr||workspace>=m->workspace_count)return false;
    m->workspace=workspace;m->active_id=0U;
    uint32_t best_z=0U;
    for(uint32_t i=0U;i<m->count;++i){Window& w=m->windows[i];
        if(w.workspace==workspace&&w.visible!=0U&&w.z_order>=best_z){best_z=w.z_order;m->active_id=w.id;}
    }
    return true;
}
inline bool set_workspace(Manager* m,uint32_t caller,uint32_t id,uint8_t workspace) noexcept {
    Window* w=find(m,id);if(w==nullptr||w->owner_pid!=caller||workspace>=m->workspace_count)return false;
    w->workspace=workspace;if(workspace!=m->workspace&&m->active_id==id)m->active_id=0U;
    return true;
}
inline uint32_t hit_test(const Manager& m,int32_t x,int32_t y) noexcept {
    uint32_t hit=0U,best_z=0U;
    for(uint32_t i=0U;i<m.count;++i){const Window& w=m.windows[i];
        if(w.visible==0U||w.workspace!=m.workspace||w.state==WindowState::Minimized||
           x<w.bounds.x||y<w.bounds.y||
           static_cast<uint64_t>(static_cast<uint32_t>(x-w.bounds.x))>=w.bounds.width||
           static_cast<uint64_t>(static_cast<uint32_t>(y-w.bounds.y))>=w.bounds.height)continue;
        if(hit==0U||w.z_order>=best_z){hit=w.id;best_z=w.z_order;}
    }
    return hit;
}
}
#endif

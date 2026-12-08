#ifndef SOSOS_DESKTOP_ENVIRONMENT_HPP
#define SOSOS_DESKTOP_ENVIRONMENT_HPP

#include "sosos/desktop_shell.hpp"
#include <stdint.h>

namespace sosos::desktop_env {
using shell::DesktopState;
using shell::PanelConfig;
using shell::PanelEdge;
using shell::Workspace;
inline constexpr uint32_t kMaxDisplays=4U,kMaxWidgets=24U,kMaxNotifications=32U;
inline constexpr uint32_t kMaxApps=32U,kMaxFileTabs=8U,kMaxPathBytes=192U;
inline constexpr uint32_t kMaxNotificationText=96U,kMaxAppName=40U;

struct ColorScheme { uint32_t background,panel,surface,surface_alt,text,muted_text,accent,danger,success,border; };
struct Theme {
    ColorScheme colors;
    uint16_t corner_radius,shadow_strength,animation_ms,ui_scale_percent;
    uint8_t dark,reduce_motion,high_contrast,reserved;
};
constexpr bool valid_theme(const Theme& t) noexcept {
    return t.corner_radius<=32U&&t.shadow_strength<=100U&&t.animation_ms<=1000U&&
        t.ui_scale_percent>=75U&&t.ui_scale_percent<=250U&&t.dark<=1U&&
        t.reduce_motion<=1U&&t.high_contrast<=1U&&t.reserved==0U;
}
constexpr Theme default_dark_theme() noexcept {
    return {{0xFF111827U,0xFF1F2937U,0xFF273449U,0xFF334155U,0xFFF8FAFCU,
        0xFFB6C2D2U,0xFF789BFFU,0xFFF87171U,0xFF86EFACU,0xFF475569U},
        10U,28U,160U,100U,1U,0U,0U,0U};
}
constexpr Theme default_light_theme() noexcept {
    return {{0xFFF1F5F9U,0xFFE2E8F0U,0xFFFFFFFFU,0xFFF8FAFCU,0xFF0F172AU,
        0xFF475569U,0xFF315EDBU,0xFFB91C1CU,0xFF166534U,0xFFCBD5E1U},
        10U,18U,160U,100U,0U,0U,0U,0U};
}
class ThemeState {
public:
    ThemeState() noexcept : current_(default_dark_theme()),revision_(1U) {}
    bool apply(const Theme& t) noexcept {
        if(!valid_theme(t))return false;current_=t;++revision_;if(revision_==0U)revision_=1U;return true;
    }
    bool set_accent(uint32_t argb) noexcept {
        current_.colors.accent=argb|0xFF000000U;++revision_;if(revision_==0U)revision_=1U;return true;
    }
    const Theme& current() const noexcept{return current_;}
    uint32_t revision() const noexcept{return revision_;}
private: Theme current_;uint32_t revision_;
};

struct Display {
    uint32_t id,width,height,refresh_millihz;
    int32_t x,y;
    uint8_t connected,primary;
    uint16_t rotation;
    uint32_t reserved;
};
class DisplayTopology {
public:
    DisplayTopology() noexcept:displays_{},count_(0U),revision_(1U){}
    bool upsert(Display d) noexcept {
        if(d.id==0U||d.width<320U||d.height<240U||d.width>8192U||d.height>8192U||
           d.refresh_millihz<1000U||d.refresh_millihz>1000000U||d.connected>1U||
           d.primary>1U||(d.primary!=0U&&d.connected==0U)||
           (d.rotation!=0U&&d.rotation!=90U&&d.rotation!=180U&&d.rotation!=270U)||
           d.reserved!=0U)return false;
        int32_t index=find(d.id);
        if(index<0){
            if(count_>=kMaxDisplays)return false;
            index=static_cast<int32_t>(count_++);
        }
        if(d.primary!=0U)
            for(uint32_t i=0U;i<count_;++i)displays_[i].primary=0U;
        displays_[static_cast<uint32_t>(index)]=d;
        normalize_primary();
        bump();
        return true;
    }
    bool remove(uint32_t id) noexcept {
        const int32_t found=find(id);
        if(found<0)return false;
        const uint32_t index=static_cast<uint32_t>(found);
        for(uint32_t i=index;i+1U<count_;++i)displays_[i]=displays_[i+1U];
        displays_[--count_]={};
        normalize_primary();
        bump();
        return true;
    }
    bool set_primary(uint32_t id) noexcept {
        const int32_t index=find(id);if(index<0||displays_[static_cast<uint32_t>(index)].connected==0U)return false;
        for(Display& item:displays_)item.primary=0U;displays_[static_cast<uint32_t>(index)].primary=1U;bump();return true;
    }
    uint32_t count()const noexcept{return count_;}
    uint32_t revision()const noexcept{return revision_;}
    const Display* at(uint32_t i)const noexcept{return i<count_?&displays_[i]:nullptr;}
    const Display* primary()const noexcept {
        for(uint32_t i=0U;i<count_;++i)if(displays_[i].primary!=0U&&displays_[i].connected!=0U)return &displays_[i];
        return nullptr;
    }
private:
    Display displays_[kMaxDisplays];uint32_t count_,revision_;
    void normalize_primary() noexcept {
        uint32_t selected=kMaxDisplays;
        for(uint32_t i=0U;i<count_;++i){
            if(displays_[i].connected==0U){
                displays_[i].primary=0U;
                continue;
            }
            if(displays_[i].primary!=0U&&selected==kMaxDisplays)selected=i;
            else displays_[i].primary=0U;
        }
        if(selected==kMaxDisplays){
            for(uint32_t i=0U;i<count_;++i)
                if(displays_[i].connected!=0U){selected=i;break;}
        }
        if(selected<kMaxDisplays)displays_[selected].primary=1U;
    }
    void bump()noexcept{++revision_;if(revision_==0U)revision_=1U;}
    int32_t find(uint32_t id)const noexcept{for(uint32_t i=0U;i<count_;++i)if(displays_[i].id==id)return static_cast<int32_t>(i);return -1;}
};

enum class WidgetKind:uint8_t{Clock,Calendar,Cpu,Memory,Network,Storage,Note,Media,Weather,Custom};
struct Widget{uint32_t id;WidgetKind kind;int32_t x,y;uint16_t width,height,display_id;uint8_t visible,reserved;};
class WidgetLayout {
public:
    WidgetLayout()noexcept:widgets_{},count_(0U),next_id_(1U){}
    bool add(WidgetKind kind,int32_t x,int32_t y,uint16_t w,uint16_t h,uint16_t display,uint32_t* out)noexcept{
        if(out==nullptr||static_cast<uint8_t>(kind)>static_cast<uint8_t>(WidgetKind::Custom)||x<0||y<0||
           w<32U||h<24U||w>2048U||h>2048U||display==0U||count_>=kMaxWidgets)return false;
        uint32_t id=next_id_++;if(id==0U)id=next_id_++;
        widgets_[count_++]={id,kind,x,y,w,h,display,1U,0U};*out=id;return true;
    }
    bool move(uint32_t id,int32_t x,int32_t y)noexcept{Widget* w=find(id);if(w==nullptr||x<0||y<0)return false;w->x=x;w->y=y;return true;}
    bool resize(uint32_t id,uint16_t w,uint16_t h)noexcept{Widget* p=find(id);if(p==nullptr||w<32U||h<24U||w>2048U||h>2048U)return false;p->width=w;p->height=h;return true;}
    bool set_visible(uint32_t id,bool v)noexcept{Widget* p=find(id);if(p==nullptr)return false;p->visible=v?1U:0U;return true;}
    bool remove(uint32_t id)noexcept{
        for(uint32_t i=0U;i<count_;++i){
            if(widgets_[i].id!=id)continue;
            for(uint32_t j=i;j+1U<count_;++j)widgets_[j]=widgets_[j+1U];
            widgets_[--count_]={};
            return true;
        }
        return false;
    }
    uint32_t count()const noexcept{return count_;}
    const Widget* at(uint32_t i)const noexcept{return i<count_?&widgets_[i]:nullptr;}
private:
    Widget widgets_[kMaxWidgets];uint32_t count_,next_id_;
    Widget* find(uint32_t id)noexcept{for(uint32_t i=0U;i<count_;++i)if(widgets_[i].id==id)return &widgets_[i];return nullptr;}
};

enum class NotificationPriority:uint8_t{Low,Normal,High,Critical};
struct Notification{uint32_t id,app_id;uint64_t timestamp;NotificationPriority priority;uint8_t sensitive,read,reserved;char title[kMaxNotificationText],body[kMaxNotificationText];};
class NotificationCenter {
public:
    NotificationCenter()noexcept:entries_{},head_(0U),count_(0U),next_id_(1U){}
    bool push(uint32_t app,uint64_t time,NotificationPriority priority,bool sensitive,
              const char* title,const char* body,uint32_t* out)noexcept{
        if(app==0U||out==nullptr||!valid_text(title)||!valid_text(body)||
           static_cast<uint8_t>(priority)>static_cast<uint8_t>(NotificationPriority::Critical))return false;
        const uint32_t index=(head_+count_)%kMaxNotifications;
        if(count_==kMaxNotifications)head_=(head_+1U)%kMaxNotifications;else ++count_;
        uint32_t id=next_id_++;if(id==0U)id=next_id_++;
        Notification n{};n.id=id;n.app_id=app;n.timestamp=time;n.priority=priority;n.sensitive=sensitive?1U:0U;
        copy(n.title,title);copy(n.body,body);entries_[index]=n;*out=id;return true;
    }
    bool mark_read(uint32_t id)noexcept{Notification* p=find(id);if(p==nullptr)return false;p->read=1U;return true;}
    bool remove(uint32_t id)noexcept{
        for(uint32_t i=0U;i<count_;++i){const uint32_t at=(head_+i)%kMaxNotifications;if(entries_[at].id!=id)continue;
            for(uint32_t j=i;j+1U<count_;++j)entries_[(head_+j)%kMaxNotifications]=entries_[(head_+j+1U)%kMaxNotifications];
            entries_[(head_+count_-1U)%kMaxNotifications]={};--count_;return true;}return false;
    }
    void clear()noexcept{for(Notification& n:entries_)n={};head_=0U;count_=0U;}
    uint32_t count()const noexcept{return count_;}
    uint32_t unread_count()const noexcept{uint32_t n=0U;for(uint32_t i=0U;i<count_;++i)if(entries_[(head_+i)%kMaxNotifications].read==0U)++n;return n;}
    const Notification* at(uint32_t i)const noexcept{return i<count_?&entries_[(head_+i)%kMaxNotifications]:nullptr;}
    bool visible_text(uint32_t id,bool locked,const char** title,const char** body)const noexcept{
        if(title==nullptr||body==nullptr)return false;const Notification* n=find_const(id);if(n==nullptr)return false;
        if(locked&&n->sensitive!=0U){*title="Notification";*body="Unlock to view";}else{*title=n->title;*body=n->body;}return true;
    }
private:
    Notification entries_[kMaxNotifications];uint32_t head_,count_,next_id_;
    static bool valid_text(const char* s)noexcept{if(s==nullptr)return false;for(uint32_t i=0U;i<kMaxNotificationText;++i)if(s[i]=='\0')return i!=0U;return false;}
    static void copy(char* d,const char* s)noexcept{uint32_t i=0U;while(i<kMaxNotificationText-1U&&s[i]!='\0'){d[i]=s[i];++i;}d[i]='\0';}
    Notification* find(uint32_t id)noexcept{for(uint32_t i=0U;i<count_;++i){Notification& n=entries_[(head_+i)%kMaxNotifications];if(n.id==id)return &n;}return nullptr;}
    const Notification* find_const(uint32_t id)const noexcept{for(uint32_t i=0U;i<count_;++i){const Notification& n=entries_[(head_+i)%kMaxNotifications];if(n.id==id)return &n;}return nullptr;}
};

enum QuickSetting:uint32_t{Wifi=1U<<0U,Bluetooth=1U<<1U,Dnd=1U<<2U,PowerSaver=1U<<3U,NightLight=1U<<4U,Firewall=1U<<5U,Vpn=1U<<6U};
inline constexpr uint32_t kQuickSettingMask=Wifi|Bluetooth|Dnd|PowerSaver|NightLight|Firewall|Vpn;
class QuickSettings {
public:
    QuickSettings()noexcept:enabled_(Firewall),revision_(1U){}
    bool set(uint32_t bit,bool value)noexcept{if(bit==0U||(bit&(bit-1U))!=0U||(bit&~kQuickSettingMask)!=0U)return false;
        if(value)enabled_|=bit;else enabled_&=~bit;++revision_;if(revision_==0U)revision_=1U;return true;}
    bool enabled(uint32_t bit)const noexcept{return bit!=0U&&(bit&~kQuickSettingMask)==0U&&(enabled_&bit)!=0U;}
    uint32_t mask()const noexcept{return enabled_;}
    uint32_t revision()const noexcept{return revision_;}
private:uint32_t enabled_,revision_;
};

enum class FileView:uint8_t{List,Details,Grid,Columns};
struct FileTab{char path[kMaxPathBytes];FileView view;uint8_t reserved[3];};
class FileManagerState {
public:
    FileManagerState()noexcept:tabs_{},count_(0U),active_(0U){}
    bool initialize(const char* path)noexcept{char candidate[kMaxPathBytes]{};if(!copy_path(candidate,path))return false;tabs_[0]={};copy(candidate,tabs_[0].path);tabs_[0].view=FileView::Details;count_=1U;active_=0U;return true;}
    bool open_tab(const char* path)noexcept{if(count_>=kMaxFileTabs)return false;char candidate[kMaxPathBytes]{};if(!copy_path(candidate,path))return false;
        tabs_[count_]={};copy(candidate,tabs_[count_].path);tabs_[count_].view=FileView::Details;active_=count_++;return true;}
    bool close_tab(uint32_t index)noexcept{if(index>=count_||count_<=1U)return false;for(uint32_t i=index;i+1U<count_;++i)tabs_[i]=tabs_[i+1U];
        tabs_[--count_]={};if(active_>=count_)active_=count_-1U;else if(active_>index)--active_;return true;}
    bool activate(uint32_t index)noexcept{if(index>=count_)return false;active_=index;return true;}
    bool navigate(const char* path)noexcept{if(count_==0U)return false;char candidate[kMaxPathBytes]{};if(!copy_path(candidate,path))return false;copy(candidate,tabs_[active_].path);return true;}
    bool set_view(FileView view)noexcept{if(count_==0U||static_cast<uint8_t>(view)>static_cast<uint8_t>(FileView::Columns))return false;tabs_[active_].view=view;return true;}
    uint32_t count()const noexcept{return count_;}
    uint32_t active()const noexcept{return active_;}
    const FileTab* tab(uint32_t i)const noexcept{return i<count_?&tabs_[i]:nullptr;}
private:
    FileTab tabs_[kMaxFileTabs];uint32_t count_,active_;
    static bool copy_path(char* out,const char* path)noexcept{if(out==nullptr||path==nullptr||path[0]!='/')return false;
        uint32_t i=0U;while(i<kMaxPathBytes-1U&&path[i]!='\0'){out[i]=path[i];++i;}if(path[i]!='\0'||i==0U)return false;
        out[i]='\0';for(++i;i<kMaxPathBytes;++i)out[i]='\0';return true;}
    static void copy(const char* in,char* out)noexcept{uint32_t i=0U;while(i<kMaxPathBytes&&in[i]!='\0'){out[i]=in[i];++i;}out[i]='\0';}
};

struct AppEntry{uint32_t id;char name[kMaxAppName];uint8_t visible;uint8_t reserved[3];};
class AppCatalog {
public:
    AppCatalog()noexcept:apps_{},count_(0U){}
    bool add(uint32_t id,const char* name)noexcept{if(id==0U||!valid_name(name)||find(id)!=nullptr||count_>=kMaxApps)return false;
        AppEntry e{};e.id=id;e.visible=1U;copy(e.name,name);apps_[count_++]=e;return true;}
    bool remove(uint32_t id)noexcept{for(uint32_t i=0U;i<count_;++i)if(apps_[i].id==id){for(uint32_t j=i;j+1U<count_;++j)apps_[j]=apps_[j+1U];apps_[--count_]={};return true;}return false;}
    uint32_t search(const char* q,uint32_t* out,uint32_t cap)const noexcept{if(q==nullptr||out==nullptr||cap==0U||q[0]=='\0')return 0U;
        uint32_t n=0U;for(uint32_t i=0U;i<count_&&n<cap;++i)if(apps_[i].visible!=0U&&contains_ci(apps_[i].name,q))out[n++]=apps_[i].id;return n;}
    uint32_t count()const noexcept{return count_;}
    const AppEntry* at(uint32_t index)const noexcept{return index<count_?&apps_[index]:nullptr;}
private:
    AppEntry apps_[kMaxApps];uint32_t count_;
    const AppEntry* find(uint32_t id)const noexcept{for(uint32_t i=0U;i<count_;++i)if(apps_[i].id==id)return &apps_[i];return nullptr;}
    static bool valid_name(const char* s)noexcept{if(s==nullptr||s[0]=='\0')return false;for(uint32_t i=0U;i<kMaxAppName;++i)if(s[i]=='\0')return i!=0U;return false;}
    static void copy(char* d,const char* s)noexcept{uint32_t i=0U;while(i<kMaxAppName-1U&&s[i]!='\0'){d[i]=s[i];++i;}d[i]='\0';}
    static char lower(char c)noexcept{return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;}
    static bool contains_ci(const char* h,const char* n)noexcept{for(uint32_t i=0U;h[i]!='\0';++i){uint32_t j=0U;while(n[j]!='\0'&&h[i+j]!='\0'&&lower(h[i+j])==lower(n[j]))++j;if(n[j]=='\0')return true;}return false;}
};
} // namespace sosos::desktop_env
#endif

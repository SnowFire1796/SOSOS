#ifndef SOSOS_DESKTOP_SHELL_VIEW_HPP
#define SOSOS_DESKTOP_SHELL_VIEW_HPP
#include "sosos/desktop_environment.hpp"
#include "sosos/software_renderer.hpp"
#include <stdint.h>
namespace sosos::desktop_env {
struct ShellViewState {
    uint16_t display_id;
    uint8_t launcher_open;
    uint8_t quick_settings_open;
    uint8_t notifications_open;
    uint8_t reserved[3];
};
inline bool render_desktop_shell(render::Surface& target,const Theme& theme,
    const DesktopState& desktop,const ShellViewState& view,const AppCatalog& apps,
    const WidgetLayout& widgets,const NotificationCenter& notifications,
    const QuickSettings& quick) noexcept {
    if(!render::valid_surface(target)||!valid_theme(theme)||view.display_id==0U||
       view.launcher_open>1U||view.quick_settings_open>1U||view.notifications_open>1U)
        return false;
    const uint32_t width=target.width,height=target.height;
    if(width<320U||height<240U)return false;
    if(!render::fill_rect(target,{0,0,width,height},theme.colors.background)||
       !render::fill_rect(target,{0,0,width,3U},theme.colors.accent))return false;
    for(uint32_t i=0U;i<widgets.count();++i){
        const Widget* widget=widgets.at(i);
        if(widget==nullptr||widget->visible==0U||widget->display_id!=view.display_id)continue;
        if(!render::fill_rect(target,{widget->x,widget->y,widget->width,widget->height},theme.colors.surface)||
           !render::fill_rect(target,{widget->x,widget->y,widget->width,2U},theme.colors.accent))return false;
        const char* label="WIDGET";
        switch(widget->kind){
        case WidgetKind::Clock:label="CLOCK";break;
        case WidgetKind::Calendar:label="CALENDAR";break;
        case WidgetKind::Cpu:label="CPU";break;
        case WidgetKind::Memory:label="MEMORY";break;
        case WidgetKind::Network:label="NETWORK";break;
        case WidgetKind::Storage:label="STORAGE";break;
        case WidgetKind::Note:label="NOTES";break;
        case WidgetKind::Media:label="MEDIA";break;
        case WidgetKind::Weather:label="WEATHER";break;
        case WidgetKind::Custom:label="PLUGIN";break;
        }
        (void)render::draw_text(target,widget->x+8,widget->y+10,label,theme.colors.text);
    }
    const PanelConfig& panel=desktop.panel();
    if(panel.visible!=0U&&(panel.display_id==0U||panel.display_id==view.display_id)){
        uint32_t thickness=panel.thickness;
        if(thickness>height)thickness=height;
        if(thickness>width)thickness=width;
        render::Rect panel_rect{};
        switch(panel.edge){
        case PanelEdge::Top:panel_rect={0,0,width,thickness};break;
        case PanelEdge::Bottom:panel_rect={0,static_cast<int32_t>(height-thickness),width,thickness};break;
        case PanelEdge::Left:panel_rect={0,0,thickness,height};break;
        case PanelEdge::Right:panel_rect={static_cast<int32_t>(width-thickness),0,thickness,height};break;
        case PanelEdge::Floating:{
            const uint32_t panel_width=width*3U/4U;
            panel_rect={static_cast<int32_t>((width-panel_width)/2U),
                static_cast<int32_t>(height-thickness-12U),panel_width,thickness};break;
        }}
        if(!render::fill_rect(target,panel_rect,theme.colors.panel))return false;
        const int32_t base_x=panel_rect.x+12;
        const int32_t base_y=panel_rect.y+static_cast<int32_t>(thickness>24U?(thickness-7U)/2U:4U);
        (void)render::draw_text(target,base_x,base_y,"SOSOS",theme.colors.text);
        uint32_t app_x=static_cast<uint32_t>(base_x)+58U;
        for(uint32_t i=0U;i<desktop.pinned_count();++i){
            const uint32_t app_id=desktop.pinned_app(i);
            if(app_id==0U||app_x+28U>=width)break;
            (void)render::fill_rect(target,{static_cast<int32_t>(app_x),panel_rect.y+6,24U,24U},theme.colors.accent);
            char digits[12]{};uint32_t n=0U,value=app_id;
            do{digits[n++]=static_cast<char>('0'+(value%10U));value/=10U;}while(value!=0U&&n<10U);
            char ordered[12]{};for(uint32_t j=0U;j<n;++j)ordered[j]=digits[n-j-1U];
            (void)render::draw_text(target,static_cast<int32_t>(app_x)+5,panel_rect.y+14,ordered,0xFFFFFFFFU);
            app_x+=34U;
        }
        const Workspace* workspace=desktop.workspace(desktop.active_workspace());
        if(workspace!=nullptr&&width>160U)
            (void)render::draw_text(target,static_cast<int32_t>(width)-150,panel_rect.y+base_y-panel_rect.y,
                                    workspace->name,theme.colors.muted_text);
    }
    if(view.launcher_open!=0U){
        const uint32_t box_w=width*2U/3U,box_h=height*3U/4U;
        const int32_t x=static_cast<int32_t>((width-box_w)/2U),y=static_cast<int32_t>((height-box_h)/2U);
        if(!render::fill_rect(target,{x,y,box_w,box_h},theme.colors.surface_alt)||
           !render::fill_rect(target,{x,y,box_w,34U},theme.colors.panel))return false;
        (void)render::draw_text(target,x+12,y+13,"APPLICATION LAUNCHER",theme.colors.text);
        const uint32_t row_limit=box_h>=63U?
            (((box_h-63U)/22U+1U)<8U?((box_h-63U)/22U+1U):8U):0U;
        uint32_t row=0U;
        for(uint32_t i=0U;i<apps.count()&&row<row_limit;++i){
            const AppEntry* app=apps.at(i);if(app==nullptr||app->visible==0U)continue;
            const int32_t row_y=y+48+static_cast<int32_t>(row*22U);
            (void)render::fill_rect(target,{x+8,row_y-4,box_w-16U,19U},theme.colors.surface);
            (void)render::draw_text(target,x+16,row_y,app->name,theme.colors.text);
            ++row;
        }
    }
    if(view.quick_settings_open!=0U){
        const int32_t x=static_cast<int32_t>(width)-190;
        if(!render::fill_rect(target,{x,12,178U,174U},theme.colors.surface_alt))return false;
        (void)render::draw_text(target,x+10,24,"QUICK SETTINGS",theme.colors.text);
        const uint32_t bits[6]={Wifi,Bluetooth,Dnd,PowerSaver,NightLight,Firewall};
        const char* labels[6]={"WIFI","BLUETOOTH","DO NOT DISTURB","POWER SAVER","NIGHT LIGHT","FIREWALL"};
        for(uint32_t i=0U;i<6U;++i){
            const int32_t y=48+static_cast<int32_t>(i*21U);
            const uint32_t color=quick.enabled(bits[i])?theme.colors.accent:theme.colors.surface;
            (void)render::fill_rect(target,{x+8,y,162U,18U},color);
            (void)render::draw_text(target,x+14,y+6,labels[i],theme.colors.text);
        }
    }
    if(view.notifications_open!=0U){
        // Keep notifications on the opposite side from Quick Settings so both
        // overlays remain independently visible on compact desktop surfaces.
        const int32_t x=12;
        const uint32_t panel_h=height>210U?height-24U:height-8U;
        if(!render::fill_rect(target,{x,12,238U,panel_h},theme.colors.surface_alt))return false;
        (void)render::draw_text(target,x+10,24,"NOTIFICATIONS",theme.colors.text);
        const uint32_t row_limit=panel_h>=72U?
            (((panel_h-72U)/42U+1U)<6U?((panel_h-72U)/42U+1U):6U):0U;
        uint32_t shown=0U;
        for(uint32_t i=0U;i<notifications.count()&&shown<row_limit;++i){
            const Notification* item=notifications.at(notifications.count()-1U-i);
            if(item==nullptr)continue;
            const int32_t y=48+static_cast<int32_t>(shown*42U);
            (void)render::fill_rect(target,{x+8,y,222U,36U},theme.colors.surface);
            (void)render::draw_text(target,x+14,y+7,item->title,theme.colors.text);
            ++shown;
        }
    }
    return true;
}
} // namespace sosos::desktop_env
#endif

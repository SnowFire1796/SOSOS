#include "sosos/desktop_shell_view.hpp"
int main(){
 using namespace sosos::desktop_env;
 uint32_t pixels[640U*480U]{};
 sosos::render::Surface surface{pixels,640U*480U,640U,480U,640U};
 Theme theme=default_dark_theme();
 DesktopState desktop;if(!desktop.initialize())return 1;
 if(!desktop.add_pinned_app(17U)||!desktop.add_pinned_app(29U))return 2;
 AppCatalog apps;if(!apps.add(17U,"Terminal")||!apps.add(29U,"File Manager"))return 3;
 WidgetLayout widgets;uint32_t clock=0U;
 if(!widgets.add(WidgetKind::Clock,20,60,150U,60U,1U,&clock))return 4;
 NotificationCenter notices;uint32_t notice=0U;
 if(!notices.push(17U,1U,NotificationPriority::Normal,false,"Build finished","Tests passed",&notice))return 5;
 QuickSettings quick;if(!quick.set(Wifi,true))return 6;
 ShellViewState view{1U,0U,0U,0U,{0U,0U,0U}};
 if(!render_desktop_shell(surface,theme,desktop,view,apps,widgets,notices,quick))return 7;
 if(pixels[0]!=theme.colors.accent)return 8;
 if(pixels[63U*640U+20U]!=theme.colors.surface)return 9;
 view.launcher_open=1U;view.quick_settings_open=1U;view.notifications_open=1U;
 if(!render_desktop_shell(surface,theme,desktop,view,apps,widgets,notices,quick))return 10;
 // Simultaneous overlays must occupy opposite sides rather than obscure one another.
 if(pixels[12U*640U+12U]!=theme.colors.surface_alt)return 12;
 if(pixels[12U*640U+(640U-190U)]!=theme.colors.surface_alt)return 13;
 if(render_desktop_shell(surface,theme,desktop,{0U,0U,0U,0U,{0U,0U,0U}},apps,widgets,notices,quick))return 11;
 PanelConfig no_panel=desktop.panel();no_panel.visible=0U;
 if(!desktop.configure_panel(no_panel))return 20;
 uint32_t small_pixels[320U*240U]{};
 sosos::render::Surface small{small_pixels,320U*240U,320U,240U,320U};
 for(uint32_t i=0U;i<12U;++i){
  const uint32_t id=100U+i;
  uint32_t notification_id=0U;
  if(!apps.add(id,"App"))return 14;
  if(!notices.push(id,i,NotificationPriority::Normal,false,"Notice","Body",
                   &notification_id))return 15;
 }
 ShellViewState small_launcher{1U,1U,0U,0U,{0U,0U,0U}};
 if(!render_desktop_shell(small,theme,desktop,small_launcher,apps,widgets,notices,quick))return 16;
 if(small_pixels[220U*320U+70U]!=theme.colors.background)return 17;
 ShellViewState small_notifications{1U,0U,0U,1U,{0U,0U,0U}};
 if(!render_desktop_shell(small,theme,desktop,small_notifications,apps,widgets,notices,quick))return 18;
 if(small_pixels[220U*320U+20U]!=theme.colors.surface_alt)return 19;
 return 0;
}

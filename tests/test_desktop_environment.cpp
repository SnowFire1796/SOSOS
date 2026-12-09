#include "sosos/desktop_environment.hpp"
int main(){
 using namespace sosos::desktop_env;
 ThemeState theme;
 if(!valid_theme(theme.current())||theme.revision()!=1U)return 1;
 Theme light=default_light_theme();light.ui_scale_percent=151U;
 if(!theme.apply(light)||theme.current().dark!=0U)return 2;
 const uint32_t rev=theme.revision();Theme bad=light;bad.ui_scale_percent=251U;
 if(theme.apply(bad)||theme.revision()!=rev)return 3;
 if(!theme.set_accent(0x00123456U)||theme.current().colors.accent!=0xFF123456U)return 4;
 DisplayTopology topology;
 if(!topology.upsert({1U,1366U,768U,60000U,0,0,1U,1U,0U,0U}))return 5;
 if(!topology.upsert({2U,1920U,1080U,144000U,1366,0,1U,0U,90U,0U}))return 6;
 if(topology.count()!=2U||topology.primary()==nullptr||topology.primary()->id!=1U)return 7;
 if(!topology.set_primary(2U)||topology.primary()->id!=2U)return 8;
 if(topology.upsert({3U,1366U,768U,60000U,0,0,0U,1U,0U,0U}))return 35;
 if(!topology.upsert({1U,1366U,768U,60000U,0,0,0U,0U,0U,0U})||
    topology.primary()==nullptr||topology.primary()->id!=2U)return 36;
 if(!topology.upsert({2U,1920U,1080U,144000U,1366,0,0U,0U,90U,0U})||
    topology.primary()!=nullptr)return 37;
 if(!topology.upsert({2U,1920U,1080U,144000U,1366,0,1U,1U,90U,0U})||
    topology.primary()==nullptr||topology.primary()->id!=2U)return 38;
 if(topology.upsert({3U,100U,100U,60000U,0,0,1U,0U,0U,0U}))return 9;
 if(!topology.upsert({1U,1366U,768U,60000U,0,0,1U,0U,0U,0U})||
    topology.primary()==nullptr||topology.primary()->id!=2U)return 39;
 if(!topology.remove(2U)||topology.primary()==nullptr||topology.primary()->id!=1U)return 10;
 WidgetLayout widgets;uint32_t clock=0U;
 if(!widgets.add(WidgetKind::Clock,10,10,180U,64U,1U,&clock)||clock==0U)return 11;
 if(!widgets.move(clock,30,40)||!widgets.resize(clock,220U,72U)||!widgets.set_visible(clock,false))return 12;
 if(widgets.at(0U)==nullptr||widgets.at(0U)->visible!=0U||widgets.at(0U)->x!=30)return 13;
 if(widgets.resize(clock,10U,10U)||!widgets.remove(clock)||widgets.count()!=0U)return 14;
 NotificationCenter notices;uint32_t first=0U;
 if(!notices.push(7U,100U,NotificationPriority::High,true,"Mail","Private subject",&first))return 15;
 const char* title=nullptr;const char* body=nullptr;
 if(!notices.visible_text(first,true,&title,&body)||title[0]!='N'||body[0]!='U')return 16;
 if(!notices.visible_text(first,false,&title,&body)||title[0]!='M'||body[0]!='P')return 17;
 if(!notices.mark_read(first)||notices.unread_count()!=0U)return 18;
 uint32_t last=0U;
 for(uint32_t i=0U;i<kMaxNotifications+3U;++i)
  if(!notices.push(8U,i,NotificationPriority::Normal,false,"Event","Body",&last))return 19;
 if(notices.count()!=kMaxNotifications||notices.at(0U)==nullptr||notices.at(0U)->timestamp!=3U)return 20;
 if(!notices.remove(last)||notices.count()!=kMaxNotifications-1U)return 21;
 QuickSettings quick;
 if(!quick.enabled(Firewall)||quick.enabled(Wifi))return 22;
 if(!quick.set(Wifi,true)||!quick.set(Firewall,false)||!quick.enabled(Wifi)||quick.enabled(Firewall))return 23;
 if(quick.set(Wifi|Vpn,true)||quick.set(1U<<20U,true))return 24;
 FileManagerState files;
 if(!files.initialize("/")||!files.open_tab("/home/user")||files.count()!=2U||files.active()!=1U)return 25;
 if(!files.set_view(FileView::Grid)||files.tab(1U)->view!=FileView::Grid)return 26;
 if(files.navigate("relative/path")||files.tab(1U)->path[0]!='/')return 27;
 char long_path[kMaxPathBytes+4U]{};for(uint32_t i=0U;i<kMaxPathBytes+2U;++i)long_path[i]='a';long_path[0]='/';
 if(files.navigate(long_path)||files.tab(1U)->path[0]!='/')return 28;
 if(!files.activate(0U)||!files.close_tab(1U)||files.count()!=1U||files.active()!=0U)return 29;
 if(files.close_tab(0U))return 30;
 AppCatalog apps;uint32_t results[4]{};
 if(!apps.add(1U,"Terminal")||!apps.add(2U,"File Manager")||apps.add(1U,"Duplicate"))return 31;
 if(apps.search("term",results,4U)!=1U||results[0]!=1U)return 32;
 if(apps.search("MANAGER",results,4U)!=1U||results[0]!=2U)return 33;
 if(!apps.remove(1U)||apps.count()!=1U||apps.search("terminal",results,4U)!=0U)return 34;
 return 0;
}

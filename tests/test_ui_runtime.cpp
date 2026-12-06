#include "sosos/ui_runtime.hpp"
#include <cstdlib>
#include <iostream>
int main(){using namespace sosos::ui;
 WidgetNode nodes[12]{};WidgetTree tree{};
 if(!initialize_tree(&tree,nodes,12U,{0,0,640U,480U}))return 1;
 AccessibilityQueue accessibility{};if(!attach_accessibility_queue(&tree,&accessibility))return 18;
 uint32_t panel=0U,first=0U,second=0U;
 if(!create_widget(&tree,tree.root,WidgetKind::Container,{20,20,300U,200U},
                   kWidgetVisible|kWidgetEnabled,&panel))return 2;
 if(!create_widget(&tree,panel,WidgetKind::Button,{30,40,100U,40U},
                   kWidgetVisible|kWidgetEnabled|kWidgetFocusable,&first))return 3;
 if(!create_widget(&tree,panel,WidgetKind::Button,{60,50,100U,40U},
                   kWidgetVisible|kWidgetEnabled|kWidgetFocusable,&second))return 4;
 if(!set_accessibility(&tree,first,AccessibilityRole::Button,"Run","Launch selected application",0U))return 15;
 AccessibilityEvent accessibility_event{};
 if(!accessibility_pop(&accessibility,&accessibility_event)||accessibility_event.type!=AccessibilityEventType::MetadataChanged||
    accessibility_event.widget_id!=first||accessibility_event.text[0]!='R')return 19;
 AccessibilityRole role{};const char* accessible_name=nullptr;const char* accessible_description=nullptr;uint32_t accessible_state=0U;
 if(!accessibility_snapshot(tree,first,&role,&accessible_name,&accessible_description,&accessible_state)||
    role!=AccessibilityRole::Button||accessible_name[0]!='R'||accessible_description[0]!='L'||accessible_state!=0U)return 16;
 if(!set_accessibility(&tree,first,AccessibilityRole::Button,"Run",nullptr,kA11yDisabled)||
    !accessibility_snapshot(tree,first,&role,&accessible_name,&accessible_description,&accessible_state)||
    accessible_state!=kA11yDisabled)return 17;
 if(hit_test(tree,70,60)!=second)return 5;
 Event down{EventType::PointerDown,1U,0U,70,60,1U,0U,0,0};
 if(dispatch_pointer(&tree,down)!=second||tree.focused!=second||tree.pointer_capture!=second)return 6;
 Event move{EventType::PointerMove,1U,0U,500,400,1U,0U,0,0};
 if(dispatch_pointer(&tree,move)!=second)return 7;
 Event up{EventType::PointerUp,0U,0U,500,400,1U,0U,0,0};
 if(dispatch_pointer(&tree,up)!=second||tree.pointer_capture!=0U)return 8;
 bool saw_activation=false;
 while(accessibility_pop(&accessibility,&accessibility_event))
  if(accessibility_event.type==AccessibilityEventType::Activated&&accessibility_event.widget_id==second)saw_activation=true;
 if(!saw_activation)return 20;
 if(!accessibility_announce(&tree,"Window ready")||!accessibility_pop(&accessibility,&accessibility_event)||
    accessibility_event.type!=AccessibilityEventType::Announcement||accessibility_event.text[0]!='W')return 21;
 if(!focus_next(&tree)||tree.focused!=first)return 9;
 if(!set_focus(&tree,second)||!set_widget_visible(&tree,second,false)||tree.focused!=0U)return 10;
 if(hit_test(tree,70,60)!=first)return 11;
 if(!set_widget_bounds(&tree,first,{200,200,50U,30U})||hit_test(tree,70,60)!=panel)return 12;
 if(!set_focus(&tree,first)||!set_widget_enabled(&tree,panel,false)||tree.focused!=0U||
    hit_test(tree,70,60)!=tree.root)return 13;
 if(create_widget(&tree,999U,WidgetKind::Button,{0,0,10U,10U},kWidgetVisible,&panel))return 14;
 std::cout<<"PASS: UI tree, accessibility event stream, z-order hit testing, focus, pointer capture, and invalidation\n";
 return EXIT_SUCCESS;}

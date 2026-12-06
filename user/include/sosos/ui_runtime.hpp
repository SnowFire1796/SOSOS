#ifndef SOSOS_UI_RUNTIME_HPP
#define SOSOS_UI_RUNTIME_HPP
#include "sosos/ui.hpp"
namespace sosos::ui {
inline constexpr uint32_t kNoWidget=0U;
inline constexpr uint32_t kWidgetVisible=1U<<0U;
inline constexpr uint32_t kWidgetEnabled=1U<<1U;
inline constexpr uint32_t kWidgetFocusable=1U<<2U;
inline constexpr uint32_t kWidgetDirty=1U<<3U;
enum class AccessibilityRole:uint8_t { None,Window,Group,Label,Button,TextField,List,ListItem,Image,Slider,Checkbox,Menu,MenuItem,Dialog };
inline constexpr uint32_t kA11yDisabled=1U<<0U,kA11ySelected=1U<<1U,kA11yExpanded=1U<<2U,
 kA11yChecked=1U<<3U,kA11yBusy=1U<<4U,kA11yHidden=1U<<5U;
struct WidgetNode {
 uint32_t id;uint32_t parent;uint32_t first_child;uint32_t next_sibling;
 Rect bounds;WidgetKind kind;uint32_t flags;AccessibilityRole accessibility_role;const char* accessible_name;const char* accessible_description;uint32_t accessibility_state;
};

enum class AccessibilityEventType:uint8_t { FocusChanged,MetadataChanged,StateChanged,Activated,Announcement };
struct AccessibilityEvent { uint32_t sequence,widget_id;AccessibilityEventType type;AccessibilityRole role;uint32_t state;char text[64]; };
struct AccessibilityQueue { AccessibilityEvent events[64U];uint32_t head,count,next_sequence; };

struct WidgetTree {
 WidgetNode* nodes;uint32_t capacity;uint32_t count;uint32_t root;
 uint32_t focused;uint32_t pointer_capture;AccessibilityQueue* accessibility;
};

inline bool valid_tree(const WidgetTree& tree) noexcept {
 return tree.nodes!=nullptr&&tree.capacity!=0U&&tree.count!=0U&&tree.count<=tree.capacity&&
        tree.root!=0U&&tree.root<=tree.count;
}
inline WidgetNode* find_widget(WidgetTree& tree,uint32_t id) noexcept {
 if(!valid_tree(tree)||id==0U||id>tree.count)return nullptr;
 WidgetNode& node=tree.nodes[id-1U];return node.id==id?&node:nullptr;
}
inline const WidgetNode* find_widget(const WidgetTree& tree,uint32_t id) noexcept {
 if(!valid_tree(tree)||id==0U||id>tree.count)return nullptr;
 const WidgetNode& node=tree.nodes[id-1U];return node.id==id?&node:nullptr;
}
inline void accessibility_emit(WidgetTree& tree,AccessibilityEventType type,uint32_t id,const char* text) noexcept {
 if(tree.accessibility==nullptr)return;
 AccessibilityQueue& q=*tree.accessibility;
 if(q.count==64U){q.head=(q.head+1U)%64U;--q.count;}
 const uint32_t tail=(q.head+q.count)%64U;AccessibilityEvent event{};
 event.sequence=q.next_sequence++;if(q.next_sequence==0U)q.next_sequence=1U;
 event.widget_id=id;event.type=type;
 const WidgetNode* node=find_widget(tree,id);
 if(node!=nullptr){event.role=node->accessibility_role;event.state=node->accessibility_state;}
 if(text!=nullptr){uint32_t i=0U;while(i<sizeof(event.text)-1U&&text[i]!='\0'){event.text[i]=text[i];++i;}event.text[i]='\0';}
 q.events[tail]=event;++q.count;
}
inline bool attach_accessibility_queue(WidgetTree* tree,AccessibilityQueue* queue) noexcept {
 if(tree==nullptr||queue==nullptr||!valid_tree(*tree))return false;
 *queue={};queue->next_sequence=1U;tree->accessibility=queue;return true;
}
inline bool accessibility_pop(AccessibilityQueue* queue,AccessibilityEvent* event) noexcept {
 if(queue==nullptr||event==nullptr||queue->count==0U)return false;
 *event=queue->events[queue->head];queue->head=(queue->head+1U)%64U;--queue->count;return true;
}
inline bool accessibility_announce(WidgetTree* tree,const char* text) noexcept {
 if(tree==nullptr||text==nullptr||!valid_tree(*tree))return false;
 accessibility_emit(*tree,AccessibilityEventType::Announcement,tree->focused,text);return true;
}


inline bool valid_bounds(const Rect& r) noexcept {
 return r.x>=0&&r.y>=0&&r.width!=0U&&r.height!=0U&&
  static_cast<uint64_t>(static_cast<uint32_t>(r.x))+r.width<=static_cast<uint64_t>(INT32_MAX)&&
  static_cast<uint64_t>(static_cast<uint32_t>(r.y))+r.height<=static_cast<uint64_t>(INT32_MAX);
}
inline bool initialize_tree(WidgetTree* tree,WidgetNode* storage,uint32_t capacity,
                            Rect root_bounds) noexcept {
 if(tree==nullptr||storage==nullptr||capacity==0U||!valid_bounds(root_bounds))return false;
 for(uint32_t i=0U;i<capacity;++i)storage[i]={};
 storage[0]={1U,0U,0U,0U,root_bounds,WidgetKind::Container,
             kWidgetVisible|kWidgetEnabled|kWidgetDirty,AccessibilityRole::Window,nullptr,nullptr,0U};
 *tree={storage,capacity,1U,1U,0U,0U,nullptr};return true;
}
inline bool create_widget(WidgetTree* tree,uint32_t parent_id,WidgetKind kind,
                          Rect bounds,uint32_t flags,uint32_t* id_out) noexcept {
 if(tree==nullptr||id_out==nullptr||!valid_tree(*tree)||!valid_bounds(bounds)||
    (flags&~(kWidgetVisible|kWidgetEnabled|kWidgetFocusable|kWidgetDirty))!=0U||
    kind>WidgetKind::ScrollView||tree->count>=tree->capacity)return false;
 WidgetNode* parent=find_widget(*tree,parent_id);if(parent==nullptr)return false;
 const uint32_t id=tree->count+1U;
 tree->nodes[id-1U]={id,parent_id,0U,0U,bounds,kind,flags|kWidgetDirty,AccessibilityRole::None,nullptr,nullptr,0U};
 if(parent->first_child==0U)parent->first_child=id;
 else{
  WidgetNode* sibling=find_widget(*tree,parent->first_child);
  if(sibling==nullptr)return false;
  while(sibling->next_sibling!=0U){
   sibling=find_widget(*tree,sibling->next_sibling);if(sibling==nullptr)return false;
  }
  sibling->next_sibling=id;
 }
 ++tree->count;*id_out=id;return true;
}
inline bool set_accessibility(WidgetTree* tree,uint32_t id,AccessibilityRole role,
                               const char* name,const char* description,
                               uint32_t state) noexcept {
 if(tree==nullptr||(static_cast<uint8_t>(role)>static_cast<uint8_t>(AccessibilityRole::Dialog))||
    (state&~(kA11yDisabled|kA11ySelected|kA11yExpanded|kA11yChecked|kA11yBusy|kA11yHidden))!=0U||
    (role!=AccessibilityRole::None&&name==nullptr))return false;
 WidgetNode* node=find_widget(*tree,id);if(node==nullptr)return false;
 node->accessibility_role=role;node->accessible_name=name;
 node->accessible_description=description;node->accessibility_state=state;
 node->flags|=kWidgetDirty;accessibility_emit(*tree,AccessibilityEventType::MetadataChanged,id,name);return true;
}
inline bool accessibility_snapshot(const WidgetTree& tree,uint32_t id,
                                   AccessibilityRole* role,const char** name,
                                   const char** description,uint32_t* state) noexcept {
 const WidgetNode* node=find_widget(tree,id);
 if(node==nullptr||role==nullptr||name==nullptr||description==nullptr||state==nullptr)return false;
 if((node->flags&kWidgetVisible)==0U||(node->accessibility_state&kA11yHidden)!=0U)return false;
 *role=node->accessibility_role;*name=node->accessible_name;
 *description=node->accessible_description;*state=node->accessibility_state;return true;
}
inline bool contains(const Rect& r,int32_t x,int32_t y) noexcept {
 if(x<r.x||y<r.y)return false;
 return static_cast<uint64_t>(static_cast<uint32_t>(x-r.x))<r.width&&
        static_cast<uint64_t>(static_cast<uint32_t>(y-r.y))<r.height;
}
inline bool ancestors_interactive(const WidgetTree& tree,const WidgetNode& node) noexcept {
 uint32_t parent=node.parent;
 for(uint32_t depth=0U;parent!=0U&&depth<tree.count;++depth){
  const WidgetNode* p=find_widget(tree,parent);
  if(p==nullptr||(p->flags&(kWidgetVisible|kWidgetEnabled))!=(kWidgetVisible|kWidgetEnabled))return false;
  parent=p->parent;
 }
 return parent==0U;
}
inline uint32_t hit_test(const WidgetTree& tree,int32_t x,int32_t y) noexcept {
 if(!valid_tree(tree))return kNoWidget;
 for(uint32_t id=tree.count;id!=0U;--id){
  const WidgetNode& node=tree.nodes[id-1U];
  if(node.id==id&&(node.flags&(kWidgetVisible|kWidgetEnabled))==
     (kWidgetVisible|kWidgetEnabled)&&contains(node.bounds,x,y)&&
     ancestors_interactive(tree,node))return id;
 }
 return kNoWidget;
}
inline bool set_focus(WidgetTree* tree,uint32_t id) noexcept {
 if(tree==nullptr)return false;
 WidgetNode* node=find_widget(*tree,id);
 if(node==nullptr||(node->flags&(kWidgetVisible|kWidgetEnabled|kWidgetFocusable))!=
                    (kWidgetVisible|kWidgetEnabled|kWidgetFocusable)||
    !ancestors_interactive(*tree,*node))return false;
 if(tree->focused!=id){tree->focused=id;accessibility_emit(*tree,AccessibilityEventType::FocusChanged,id,nullptr);}return true;
}
inline bool focus_next(WidgetTree* tree) noexcept {
 if(tree==nullptr||!valid_tree(*tree))return false;
 for(uint32_t offset=1U;offset<=tree->count;++offset){
  const uint32_t id=((tree->focused+offset-1U)%tree->count)+1U;
  WidgetNode* node=find_widget(*tree,id);
  if(node!=nullptr&&(node->flags&(kWidgetVisible|kWidgetEnabled|kWidgetFocusable))==
                     (kWidgetVisible|kWidgetEnabled|kWidgetFocusable)&&
     ancestors_interactive(*tree,*node)){return set_focus(tree,id);}
 }
 return false;
}
inline bool is_descendant(const WidgetTree& tree,uint32_t candidate,uint32_t ancestor) noexcept {
 for(uint32_t depth=0U;candidate!=0U&&depth<tree.count;++depth){
  if(candidate==ancestor)return true;
  const WidgetNode* node=find_widget(tree,candidate);if(node==nullptr)return false;
  candidate=node->parent;
 }
 return false;
}
inline void clear_inactive_targets(WidgetTree& tree,uint32_t id) noexcept {
 if(is_descendant(tree,tree.focused,id)){tree.focused=0U;accessibility_emit(tree,AccessibilityEventType::FocusChanged,0U,nullptr);}
 if(is_descendant(tree,tree.pointer_capture,id))tree.pointer_capture=0U;
}
inline bool set_widget_visible(WidgetTree* tree,uint32_t id,bool visible) noexcept {
 if(tree==nullptr)return false;WidgetNode* node=find_widget(*tree,id);if(node==nullptr)return false;
 if(visible)node->flags|=kWidgetVisible;else node->flags&=~kWidgetVisible;
 node->flags|=kWidgetDirty;
 if(!visible)clear_inactive_targets(*tree,id);
 accessibility_emit(*tree,AccessibilityEventType::StateChanged,id,nullptr);return true;
}
inline bool set_widget_enabled(WidgetTree* tree,uint32_t id,bool enabled) noexcept {
 if(tree==nullptr)return false;WidgetNode* node=find_widget(*tree,id);if(node==nullptr)return false;
 if(enabled)node->flags|=kWidgetEnabled;else node->flags&=~kWidgetEnabled;
 node->flags|=kWidgetDirty;
 if(!enabled)clear_inactive_targets(*tree,id);
 accessibility_emit(*tree,AccessibilityEventType::StateChanged,id,nullptr);return true;
}
inline bool set_widget_bounds(WidgetTree* tree,uint32_t id,Rect bounds) noexcept {
 if(tree==nullptr||!valid_bounds(bounds))return false;
 WidgetNode* node=find_widget(*tree,id);if(node==nullptr)return false;
 node->bounds=bounds;node->flags|=kWidgetDirty;return true;
}
inline uint32_t dispatch_pointer(WidgetTree* tree,const Event& event) noexcept {
 if(tree==nullptr||!valid_tree(*tree))return kNoWidget;
 const bool down=event.type==EventType::PointerDown||event.type==EventType::TouchBegin||
                 event.type==EventType::PenDown;
 const bool up=event.type==EventType::PointerUp||event.type==EventType::TouchEnd||
               event.type==EventType::PenUp;
 const bool pointer=down||up||event.type==EventType::PointerMove||
  event.type==EventType::TouchMove||event.type==EventType::PenHover||
  event.type==EventType::PenMove;
 if(!pointer)return kNoWidget;
 uint32_t target=tree->pointer_capture!=0U&&find_widget(*tree,tree->pointer_capture)!=nullptr
  ?tree->pointer_capture:hit_test(*tree,event.x,event.y);
 if(down){
  if(target!=0U){WidgetNode* node=find_widget(*tree,target);
   if(node!=nullptr&&(node->flags&kWidgetFocusable)!=0U)(void)set_focus(tree,target);
   tree->pointer_capture=target;}
 }else if(up){
  const uint32_t captured=tree->pointer_capture;
  if(captured!=0U&&captured==target){const WidgetNode* node=find_widget(*tree,captured);
   if(node!=nullptr&&node->kind==WidgetKind::Button)accessibility_emit(*tree,AccessibilityEventType::Activated,captured,nullptr);}
  tree->pointer_capture=0U;
 }
 return target;
}
}
#endif

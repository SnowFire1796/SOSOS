#ifndef SOSOS_UI_HPP
#define SOSOS_UI_HPP
#include <stdint.h>
namespace sosos::ui {
inline constexpr uint32_t kFrameworkMajor=1U,kFrameworkMinor=0U;
struct Size{uint32_t width;uint32_t height;};
struct Rect{int32_t x;int32_t y;uint32_t width;uint32_t height;};
struct Insets{uint16_t left;uint16_t top;uint16_t right;uint16_t bottom;};
struct Color{uint8_t red;uint8_t green;uint8_t blue;uint8_t alpha;};
struct Theme{Color background;Color surface;Color text;Color muted_text;Color accent;Color border;};
enum class WidgetKind:uint8_t{Container,Label,Button,Image,TextField,List,ScrollView};
enum class LayoutAxis:uint8_t{Horizontal,Vertical};
struct LayoutItem{uint32_t preferred_extent;uint16_t flex;uint16_t minimum_extent;};
enum class EventType:uint8_t{KeyDown,KeyUp,PointerMove,PointerDown,PointerUp,TouchBegin,TouchMove,TouchEnd,PenHover,PenDown,PenMove,PenUp};
struct Event{EventType type;uint8_t buttons;uint16_t modifiers;int32_t x;int32_t y;uint32_t pointer_id;uint16_t pressure;int16_t tilt_x;int16_t tilt_y;};
constexpr bool layout(const LayoutItem* items,uint32_t count,Rect bounds,LayoutAxis axis,uint32_t gap,Rect* out) noexcept {
 if(items==nullptr||out==nullptr||count==0U||bounds.width==0U||bounds.height==0U||bounds.x<0||bounds.y<0)return false;
 const uint32_t available=axis==LayoutAxis::Horizontal?bounds.width:bounds.height;
 const uint64_t origin=axis==LayoutAxis::Horizontal?static_cast<uint32_t>(bounds.x):static_cast<uint32_t>(bounds.y);
 if(origin+available>static_cast<uint64_t>(INT32_MAX))return false;
 if(count>1U&&gap>available/(count-1U))return false;
 const uint32_t gaps=count>1U?gap*(count-1U):0U;if(gaps>available)return false;
 const uint32_t content=available-gaps;uint64_t preferred=0U,flex_total=0U;
 for(uint32_t i=0U;i<count;++i){preferred+=items[i].preferred_extent;flex_total+=items[i].flex;
  if(items[i].preferred_extent<items[i].minimum_extent)return false;}
 if(preferred>content)return false;
 const uint32_t remaining=content-static_cast<uint32_t>(preferred);
 if(remaining!=0U&&flex_total==0U)return false;
 uint32_t cursor=static_cast<uint32_t>(origin),distributed=0U;
 for(uint32_t i=0U;i<count;++i){uint32_t extent=items[i].preferred_extent;
  if(items[i].flex!=0U&&flex_total!=0U){const uint32_t share=static_cast<uint32_t>((static_cast<uint64_t>(remaining)*items[i].flex)/flex_total);extent+=share;distributed+=share;}
  if(i+1U==count&&distributed<remaining)extent+=remaining-distributed;
  if(axis==LayoutAxis::Horizontal)out[i]={static_cast<int32_t>(cursor),bounds.y,extent,bounds.height};
  else out[i]={bounds.x,static_cast<int32_t>(cursor),bounds.width,extent};
  cursor+=extent;if(i+1U<count)cursor+=gap;}
 return true;
}
}
#endif

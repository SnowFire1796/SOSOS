#ifndef SOSOS_GRAPHICS_FORMAT_HPP
#define SOSOS_GRAPHICS_FORMAT_HPP
#include <stdint.h>
namespace sosos::graphics {
inline constexpr uint64_t kPhysicalLimit=512ULL*1024ULL*1024ULL*1024ULL;
inline constexpr uint32_t kMaximumDimension=4096U;
struct FramebufferInfo { uint64_t address;uint32_t pitch;uint32_t width;uint32_t height;
 uint16_t bits_per_pixel;uint8_t red_mask_size;uint8_t red_field_position;
 uint8_t green_mask_size;uint8_t green_field_position;uint8_t blue_mask_size;uint8_t blue_field_position; };
struct Rect { int32_t x;int32_t y;uint32_t width;uint32_t height; };
constexpr bool channel_valid(uint8_t size,uint8_t position) noexcept {
 return size!=0U&&size<=8U&&position<32U&&static_cast<uint16_t>(size)+position<=32U;
}
constexpr bool masks_do_not_overlap(const FramebufferInfo& i) noexcept {
 const uint64_t r=((1ULL<<i.red_mask_size)-1ULL)<<i.red_field_position;
 const uint64_t g=((1ULL<<i.green_mask_size)-1ULL)<<i.green_field_position;
 const uint64_t b=((1ULL<<i.blue_mask_size)-1ULL)<<i.blue_field_position;
 return (r&g)==0U&&(r&b)==0U&&(g&b)==0U;
}
constexpr bool valid_framebuffer(const FramebufferInfo& i) noexcept {
 if(i.address==0U||(i.address&0xFFFULL)!=0U||i.width<640U||i.height<480U||
    i.width>kMaximumDimension||i.height>kMaximumDimension||i.bits_per_pixel!=32U||
    (i.pitch&3U)!=0U||i.pitch<i.width*4U)return false;
 if(!channel_valid(i.red_mask_size,i.red_field_position)||
    !channel_valid(i.green_mask_size,i.green_field_position)||
    !channel_valid(i.blue_mask_size,i.blue_field_position)||!masks_do_not_overlap(i))return false;
 const uint64_t bytes=static_cast<uint64_t>(i.pitch)*i.height;
 if(bytes==0U||i.address>UINT64_MAX-bytes)return false;
 return i.address+bytes<=kPhysicalLimit;
}
constexpr uint32_t channel_value(uint8_t v,uint8_t size,uint8_t pos) noexcept {
 const uint32_t maximum=(1U<<size)-1U;
 return (((static_cast<uint32_t>(v)*maximum+127U)/255U)<<pos);
}
constexpr uint32_t pack_rgb(const FramebufferInfo& i,uint8_t r,uint8_t g,uint8_t b) noexcept {
 if(!valid_framebuffer(i))return 0U;
 return channel_value(r,i.red_mask_size,i.red_field_position)|
        channel_value(g,i.green_mask_size,i.green_field_position)|
        channel_value(b,i.blue_mask_size,i.blue_field_position);
}
constexpr bool clip_rect(const Rect& in,uint32_t sw,uint32_t sh,Rect* out) noexcept {
 if(out==nullptr||in.width==0U||in.height==0U||sw==0U||sh==0U)return false;
 const int64_t l=in.x,t=in.y,r=l+static_cast<int64_t>(in.width),b=t+static_cast<int64_t>(in.height);
 const int64_t cl=l<0?0:l,ct=t<0?0:t,cr=r>sw?sw:r,cb=b>sh?sh:b;
 if(cl>=cr||ct>=cb)return false;
 *out={static_cast<int32_t>(cl),static_cast<int32_t>(ct),
       static_cast<uint32_t>(cr-cl),static_cast<uint32_t>(cb-ct)};
 return true;
}
}
#endif

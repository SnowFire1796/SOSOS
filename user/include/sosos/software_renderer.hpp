#ifndef SOSOS_SOFTWARE_RENDERER_HPP
#define SOSOS_SOFTWARE_RENDERER_HPP
#include <stdint.h>
namespace sosos::render {
inline constexpr uint32_t kMaxSurfaceDimension=4096U;
struct Surface { uint32_t* pixels;uint64_t capacity_pixels;uint32_t width;uint32_t height;uint32_t stride; };
struct Rect { int32_t x;int32_t y;uint32_t width;uint32_t height; };
constexpr bool valid_surface(const Surface& s) noexcept {
 return s.pixels!=nullptr&&s.width!=0U&&s.height!=0U&&
  s.width<=kMaxSurfaceDimension&&s.height<=kMaxSurfaceDimension&&
  s.stride>=s.width&&static_cast<uint64_t>(s.stride)*s.height<=s.capacity_pixels;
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
inline bool fill_rect(Surface& s,const Rect& rect,uint32_t argb) noexcept {
 Rect c{};if(!valid_surface(s)||!clip_rect(rect,s.width,s.height,&c))return false;
 for(uint32_t y=0U;y<c.height;++y){
  uint32_t* row=s.pixels+static_cast<uint64_t>(static_cast<uint32_t>(c.y)+y)*s.stride+
                 static_cast<uint32_t>(c.x);
  for(uint32_t x=0U;x<c.width;++x)row[x]=argb;
 }
 return true;
}
constexpr uint32_t blend_argb(uint32_t dst,uint32_t src) noexcept {
 const uint32_t a=(src>>24U)&0xFFU,inv=255U-a;
 const uint32_t sr=(src>>16U)&0xFFU,sg=(src>>8U)&0xFFU,sb=src&0xFFU;
 const uint32_t dr=(dst>>16U)&0xFFU,dg=(dst>>8U)&0xFFU,db=dst&0xFFU;
 const uint32_t r=(sr*a+dr*inv+127U)/255U;
 const uint32_t g=(sg*a+dg*inv+127U)/255U;
 const uint32_t b=(sb*a+db*inv+127U)/255U;
 return 0xFF000000U|(r<<16U)|(g<<8U)|b;
}
inline bool blend_rect(Surface& s,const Rect& rect,uint32_t argb) noexcept {
 Rect c{};if(!valid_surface(s)||!clip_rect(rect,s.width,s.height,&c))return false;
 for(uint32_t y=0U;y<c.height;++y){
  uint32_t* row=s.pixels+static_cast<uint64_t>(static_cast<uint32_t>(c.y)+y)*s.stride+
                 static_cast<uint32_t>(c.x);
  for(uint32_t x=0U;x<c.width;++x)row[x]=blend_argb(row[x],argb);
 }
 return true;
}
inline bool put_pixel(Surface& s,int32_t x,int32_t y,uint32_t argb) noexcept {
 if(!valid_surface(s)||x<0||y<0||static_cast<uint32_t>(x)>=s.width||
    static_cast<uint32_t>(y)>=s.height)return false;
 s.pixels[static_cast<uint64_t>(static_cast<uint32_t>(y))*s.stride+
          static_cast<uint32_t>(x)]=argb;return true;
}
inline bool draw_line(Surface& s,int32_t x0,int32_t y0,int32_t x1,int32_t y1,
                      uint32_t argb) noexcept {
 if(!valid_surface(s)||x0<0||y0<0||x1<0||y1<0||
    static_cast<uint32_t>(x0)>=s.width||static_cast<uint32_t>(x1)>=s.width||
    static_cast<uint32_t>(y0)>=s.height||static_cast<uint32_t>(y1)>=s.height)return false;
 const int32_t dx=x1>=x0?x1-x0:x0-x1,dy=y1>=y0?y1-y0:y0-y1;
 const int32_t sx=x0<x1?1:-1,sy=y0<y1?1:-1;
 int32_t error=dx-dy;
 for(;;){
  (void)put_pixel(s,x0,y0,argb);if(x0==x1&&y0==y1)break;
  const int32_t twice=error*2;
  if(twice>-dy){error-=dy;x0+=sx;}
  if(twice<dx){error+=dx;y0+=sy;}
 }
 return true;
}
struct Glyph { uint8_t rows[7]; };
constexpr Glyph glyph(char c) noexcept {
 switch(c){
 case 'A':return {{14,17,17,31,17,17,17}};case 'B':return {{30,17,17,30,17,17,30}};
 case 'C':return {{14,17,16,16,16,17,14}};case 'D':return {{30,17,17,17,17,17,30}};
 case 'E':return {{31,16,16,30,16,16,31}};case 'F':return {{31,16,16,30,16,16,16}};
 case 'G':return {{14,17,16,23,17,17,15}};case 'H':return {{17,17,17,31,17,17,17}};
 case 'I':return {{14,4,4,4,4,4,14}};case 'J':return {{7,2,2,2,18,18,12}};
 case 'K':return {{17,18,20,24,20,18,17}};case 'L':return {{16,16,16,16,16,16,31}};
 case 'M':return {{17,27,21,21,17,17,17}};case 'N':return {{17,25,21,19,17,17,17}};
 case 'O':return {{14,17,17,17,17,17,14}};case 'P':return {{30,17,17,30,16,16,16}};
 case 'Q':return {{14,17,17,17,21,18,13}};case 'R':return {{30,17,17,30,20,18,17}};
 case 'S':return {{15,16,16,14,1,1,30}};case 'T':return {{31,4,4,4,4,4,4}};
 case 'U':return {{17,17,17,17,17,17,14}};case 'V':return {{17,17,17,17,17,10,4}};
 case 'W':return {{17,17,17,21,21,21,10}};case 'X':return {{17,17,10,4,10,17,17}};
 case 'Y':return {{17,17,10,4,4,4,4}};case 'Z':return {{31,1,2,4,8,16,31}};
 case '0':return {{14,17,19,21,25,17,14}};case '1':return {{4,12,4,4,4,4,14}};
 case '2':return {{14,17,1,2,4,8,31}};case '3':return {{30,1,1,14,1,1,30}};
 case '4':return {{2,6,10,18,31,2,2}};case '5':return {{31,16,16,30,1,1,30}};
 case '6':return {{14,16,16,30,17,17,14}};case '7':return {{31,1,2,4,8,8,8}};
 case '8':return {{14,17,17,14,17,17,14}};case '9':return {{14,17,17,15,1,1,14}};
 case '-':return {{0,0,0,31,0,0,0}};case ':':return {{0,4,4,0,4,4,0}};
 case '.':return {{0,0,0,0,0,6,6}};
 default:return {{0,0,0,0,0,0,0}};
 }
}
inline bool draw_text(Surface& s,int32_t x,int32_t y,const char* text,
                      uint32_t argb,uint32_t scale=1U) noexcept {
 if(!valid_surface(s)||text==nullptr||scale==0U||scale>8U)return false;
 int64_t cursor=x;bool drew=false;
 for(uint32_t i=0U;text[i]!='\0'&&i<128U;++i){
  char c=text[i];if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');
  const Glyph g=glyph(c);
  for(uint32_t row=0U;row<7U;++row)for(uint32_t col=0U;col<5U;++col){
   if((g.rows[row]&static_cast<uint8_t>(1U<<(4U-col)))==0U)continue;
   for(uint32_t sy=0U;sy<scale;++sy)for(uint32_t sx=0U;sx<scale;++sx){
    const int64_t px=cursor+static_cast<int64_t>(col*scale+sx);
    const int64_t py=static_cast<int64_t>(y)+static_cast<int64_t>(row*scale+sy);
    if(px>=INT32_MIN&&px<=INT32_MAX&&py>=INT32_MIN&&py<=INT32_MAX)
     drew=put_pixel(s,static_cast<int32_t>(px),static_cast<int32_t>(py),argb)||drew;
   }
  }
  cursor+=static_cast<int64_t>(6U*scale);
 }
 return drew;
}
}
#endif

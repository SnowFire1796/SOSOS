#include "sosos/graphics.hpp"
#include "sosos/graphics_format.hpp"
namespace sosos::graphics {
namespace {
FramebufferInfo mode{};volatile uint32_t* pixels=nullptr;uint32_t stride=0U;
uint32_t color(uint8_t r,uint8_t g,uint8_t b) noexcept{return pack_rgb(mode,r,g,b);}
void rectangle(int32_t x,int32_t y,uint32_t w,uint32_t h,uint32_t value) noexcept {
 Rect c{};if(pixels==nullptr||!clip_rect({x,y,w,h},mode.width,mode.height,&c))return;
 for(uint32_t row=0U;row<c.height;++row){
  volatile uint32_t* line=pixels+static_cast<uint64_t>(static_cast<uint32_t>(c.y)+row)*stride+
                         static_cast<uint32_t>(c.x);
  for(uint32_t col=0U;col<c.width;++col)line[col]=value;
 }
}
struct Glyph{uint8_t rows[7];};
Glyph glyph(char c) noexcept {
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
 case '.':return {{0,0,0,0,0,6,6}};case '/':return {{1,2,2,4,8,8,16}};
 default:return {{0,0,0,0,0,0,0}};
 }
}
void text(int32_t x,int32_t y,const char* s,uint32_t fg,uint32_t bg,uint32_t scale=2U) noexcept {
 if(s==nullptr||scale==0U)return;
 int32_t cursor=x;
 for(uint32_t i=0U;s[i]!='\0'&&i<96U;++i){
  char c=s[i];if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');
  const Glyph g=glyph(c);
  for(uint32_t row=0U;row<7U;++row)for(uint32_t col=0U;col<5U;++col){
   const bool on=(g.rows[row]&static_cast<uint8_t>(1U<<(4U-col)))!=0U;
   rectangle(cursor+static_cast<int32_t>(col*scale),y+static_cast<int32_t>(row*scale),
             scale,scale,on?fg:bg);
  }
  cursor+=static_cast<int32_t>(6U*scale);
 }
}
}
bool initialize(const BootInfoV1& info) noexcept {
 mode={info.framebuffer_address,info.framebuffer_pitch,info.framebuffer_width,
  info.framebuffer_height,info.framebuffer_bpp,info.red_mask_size,info.red_field_position,
  info.green_mask_size,info.green_field_position,info.blue_mask_size,info.blue_field_position};
 if(!valid_framebuffer(mode))return false;
 pixels=reinterpret_cast<volatile uint32_t*>(static_cast<uintptr_t>(mode.address));
 stride=mode.pitch/4U;return true;
}
bool available() noexcept{return pixels!=nullptr;}
uint32_t width() noexcept{return available()?mode.width:0U;}
uint32_t height() noexcept{return available()?mode.height:0U;}
bool present_span(uint32_t y,uint32_t x,const uint32_t* argb,uint32_t count) noexcept {
 if(!available()||argb==nullptr||y>=mode.height||count==0U||x>mode.width||count>mode.width-x)return false;
 volatile uint32_t* destination=pixels+static_cast<uint64_t>(y)*stride+x;
 for(uint32_t i=0U;i<count;++i){
  const uint32_t value=argb[i];
  destination[i]=pack_rgb(mode,static_cast<uint8_t>((value>>16U)&0xFFU),
                          static_cast<uint8_t>((value>>8U)&0xFFU),
                          static_cast<uint8_t>(value&0xFFU));
 }
 return true;
}
bool present_row(uint32_t y,const uint32_t* argb,uint32_t count) noexcept {
 return count==mode.width&&present_span(y,0U,argb,count);
}
void draw_core_desktop() noexcept {
 if(!available())return;
 const uint32_t bg=color(20U,25U,38U),panel=color(31U,39U,56U),light=color(44U,55U,76U);
 const uint32_t accent=color(116U,151U,255U),white=color(239U,243U,250U);
 const uint32_t muted=color(163U,177U,199U),dark=color(14U,19U,30U);
 rectangle(0,0,mode.width,mode.height,bg);rectangle(0,0,mode.width,42U,panel);
 rectangle(0,0,5U,mode.height,accent);text(24,14,"SOSOS",white,panel,2U);
 text(static_cast<int32_t>(mode.width)-250,16,"CORE DESKTOP M21",muted,panel,1U);
 const uint32_t ww=mode.width*3U/4U,wh=mode.height*3U/5U;
 const int32_t wx=static_cast<int32_t>((mode.width-ww)/2U),wy=static_cast<int32_t>((mode.height-wh)/2U);
 rectangle(wx+6,wy+8,ww,wh,dark);rectangle(wx,wy,ww,wh,panel);
 rectangle(wx,wy,ww,38U,light);rectangle(wx,wy,4U,wh,accent);
 text(wx+18,wy+13,"WELCOME TO SOSOS",white,light,2U);
 text(wx+28,wy+82,"GRAPHICS FOUNDATION ONLINE",white,panel,2U);
 text(wx+28,wy+112,"SOFTWARE FRAMEBUFFER / RGBX8888",muted,panel,1U);
 text(wx+28,wy+145,"INPUT AND UI FRAMEWORK READYING",muted,panel,1U);
 text(wx+28,wy+178,"EARLY CORE DESKTOP BUILD",accent,panel,1U);
 const uint32_t dw=mode.width/3U;const int32_t dx=static_cast<int32_t>((mode.width-dw)/2U);
 const int32_t dy=static_cast<int32_t>(mode.height)-68;rectangle(dx,dy,dw,48U,panel);
 for(uint32_t i=0U;i<4U;++i){const int32_t x=dx+16+static_cast<int32_t>(i*58U);
  rectangle(x,dy+8,32U,32U,light);rectangle(x+5,dy+5,5U,5U,accent);}
}
}

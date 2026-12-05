#ifndef SOSOS_TEXT_RENDERER_HPP
#define SOSOS_TEXT_RENDERER_HPP
#include "sosos/unicode_text.hpp"
#include "sosos/software_renderer.hpp"
namespace sosos::text {
inline bool draw_utf8(render::Surface& target,const FontFace& font,int32_t x,int32_t y,
                      const char* utf8,uint32_t bytes,uint32_t argb,
                      bool force_rtl=false) noexcept {
 if(!render::valid_surface(target)||font.lookup==nullptr||utf8==nullptr||bytes==0U||bytes>4096U)return false;
 uint32_t codepoints[1024U]{};uint32_t count=0U;
 for(uint32_t offset=0U;offset<bytes;){
  const Decode decoded=decode_one(reinterpret_cast<const uint8_t*>(utf8)+offset,bytes-offset);
  if(decoded.bytes==0U||count==1024U)return false;
  codepoints[count++]=decoded.codepoint;offset+=decoded.bytes;
 }
 uint32_t shaped[1024U]{};uint32_t shaped_count=0U;
 if(!shape_arabic(codepoints,count,shaped,1024U,&shaped_count))return false;
 uint32_t order[1024U]{};uint8_t levels[1024U]{};
 if(!visual_order_uax9(shaped,shaped_count,force_rtl||paragraph_rtl_uax9(shaped,shaped_count),order,levels))return false;
 int64_t cursor=x;int64_t mark_anchor=x;bool drew=false;
 for(uint32_t visual=0U;visual<shaped_count;++visual){
  const uint32_t raw_cp=shaped[order[visual]];
  if(bidi_format_control(raw_cp)||default_ignorable(raw_cp))continue; // Layout controls and default-ignorables are not glyphs.
  const uint32_t cp=(levels[order[visual]]&1U)!=0U?mirrored_codepoint(raw_cp):raw_cp;GlyphBitmap glyph{};
  if(!font.lookup(font.context,cp,&glyph)||glyph.alpha==nullptr||glyph.width==0U||
     glyph.height==0U||glyph.stride==0U||glyph.advance>4096U)return false;
  const bool mark=combining(cp);const int64_t origin=mark?mark_anchor:cursor;
  const int64_t top=static_cast<int64_t>(y)+font.line_height-glyph.bearing_y;
  for(uint32_t gy=0U;gy<glyph.height;++gy)for(uint32_t gx=0U;gx<glyph.width;++gx){
   uint8_t alpha=0U;
   if(glyph.bitpacked!=0U){
    const uint8_t mask=static_cast<uint8_t>(0x80U>>(gx&7U));
    alpha=(glyph.alpha[static_cast<uint64_t>(gy)*glyph.stride+gx/8U]&mask)!=0U?255U:0U;
   }else alpha=glyph.alpha[static_cast<uint64_t>(gy)*glyph.stride+gx];
   if(alpha==0U)continue;
   const int64_t px=origin+glyph.bearing_x+gx,py=top+gy;
   if(px<0||py<0||px>=target.width||py>=target.height)continue;
   uint32_t& pixel=target.pixels[static_cast<uint64_t>(py)*target.stride+static_cast<uint64_t>(px)];
   const uint32_t source=(static_cast<uint32_t>(alpha)<<24U)|(argb&0x00FFFFFFU);
   pixel=render::blend_argb(pixel,source);drew=true;
  }
  if(!mark){mark_anchor=cursor;cursor+=glyph.advance;}
 }
 return drew;
}
}
#endif

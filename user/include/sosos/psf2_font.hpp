#ifndef SOSOS_PSF2_FONT_HPP
#define SOSOS_PSF2_FONT_HPP
#include "sosos/unicode_text.hpp"
namespace sosos::text {
struct Psf2Font {
 const uint8_t* bytes;uint64_t size;uint32_t header_bytes,glyph_count,char_size,width,height;
 uint64_t glyph_offset,unicode_offset;
};
constexpr uint32_t read_le32(const uint8_t* p) noexcept {
 return static_cast<uint32_t>(p[0])|(static_cast<uint32_t>(p[1])<<8U)|
        (static_cast<uint32_t>(p[2])<<16U)|(static_cast<uint32_t>(p[3])<<24U);
}
inline bool open_psf2(const uint8_t* data,uint64_t size,Psf2Font* output) noexcept {
 if(data==nullptr||output==nullptr||size<32U||read_le32(data)!=0x864AB572U)return false;
 const uint32_t header=read_le32(data+8U),flags=read_le32(data+12U);
 const uint32_t count=read_le32(data+16U),char_size=read_le32(data+20U);
 const uint32_t height=read_le32(data+24U),width=read_le32(data+28U);
 if(header<32U||header>size||count==0U||count>65536U||char_size==0U||
    width==0U||width>32U||height==0U||height>64U||
    static_cast<uint64_t>(width+7U)/8U*height>char_size||
    static_cast<uint64_t>(count)*char_size>size-header)return false;
 const uint64_t unicode=static_cast<uint64_t>(header)+static_cast<uint64_t>(count)*char_size;
 if((flags&1U)!=0U&&unicode>=size)return false;
 *output={data,size,header,count,char_size,width,height,header,unicode};return true;
}
inline bool psf2_lookup(void* context,uint32_t codepoint,GlyphBitmap* output) noexcept {
 if(context==nullptr||output==nullptr)return false;
 const auto& font=*static_cast<const Psf2Font*>(context);
 if(!scalar(codepoint))return false;
 uint32_t glyph=UINT32_MAX;
 if(font.unicode_offset==static_cast<uint64_t>(font.header_bytes)+static_cast<uint64_t>(font.glyph_count)*font.char_size){
  uint64_t cursor=font.unicode_offset;
  for(uint32_t index=0U;index<font.glyph_count&&cursor<font.size;++index){
   bool found=false;bool sequence=false;
   while(cursor<font.size){
    const uint8_t byte=font.bytes[cursor++];
    if(byte==0xFFU)break;
    if(byte==0xFEU){sequence=true;continue;}
    if(sequence)continue;
    const Decode decoded=decode_one(font.bytes+cursor-1U,static_cast<uint32_t>(font.size-cursor+1U));
    if(!decoded.valid)return false;
    cursor+=decoded.bytes-1U;if(decoded.codepoint==codepoint)found=true;
   }
   if(found){glyph=index;break;}
  }
 }else if(codepoint<font.glyph_count)glyph=codepoint;
 if(glyph==UINT32_MAX)return false;
 const uint64_t offset=font.glyph_offset+static_cast<uint64_t>(glyph)*font.char_size;
 if(offset>font.size||font.char_size>font.size-offset)return false;
 const uint32_t row_bytes=(font.width+7U)/8U;
 *output={font.bytes+offset,static_cast<uint16_t>(font.width),static_cast<uint16_t>(font.height),
          static_cast<uint16_t>(row_bytes),0,static_cast<int16_t>(font.height),static_cast<uint16_t>(font.width),1U};
 return true;
}
inline FontFace make_psf2_face(Psf2Font* font) noexcept {
 return {font,psf2_lookup,static_cast<uint16_t>(font==nullptr?0U:font->height)};
}
}
#endif

#include "sosos/psf2_font.hpp"
#include "sosos/font_service_protocol.hpp"
#include "ArabicFont_Amiri16.h"
#include "sosos/text_renderer.hpp"
#include <cstdlib>
#include <iostream>
int main(){using namespace sosos::text;
 uint8_t font_bytes[53U]{};
 auto put32=[&](uint32_t offset,uint32_t value){font_bytes[offset]=static_cast<uint8_t>(value);font_bytes[offset+1U]=static_cast<uint8_t>(value>>8U);font_bytes[offset+2U]=static_cast<uint8_t>(value>>16U);font_bytes[offset+3U]=static_cast<uint8_t>(value>>24U);};
 put32(0U,0x864AB572U);put32(8U,32U);put32(12U,1U);put32(16U,2U);put32(20U,8U);put32(24U,8U);put32(28U,8U);
 font_bytes[32U]=0xFFU;font_bytes[40U]=0x18U;
 uint32_t cursor=48U;font_bytes[cursor++]='A';font_bytes[cursor++]=0xFFU;
 font_bytes[cursor++]=0xD8U;font_bytes[cursor++]=0xB3U;font_bytes[cursor++]=0xFFU;
 Psf2Font font{};if(!open_psf2(font_bytes,sizeof(font_bytes),&font))return 1;
 GlyphBitmap glyph{};if(!psf2_lookup(&font,0x0633U,&glyph)||glyph.width!=8U||glyph.height!=8U||glyph.bitpacked==0U)return 2;
 if(psf2_lookup(&font,0x10FFFFU,&glyph))return 3;
 uint32_t pixels[32U*16U]{};sosos::render::Surface surface{pixels,32U*16U,32U,16U,32U};
 const FontFace face=make_psf2_face(&font);
 if(!draw_utf8(surface,face,0,0,"A",1U,0xFFFFFFFFU))return 4;
 if(pixels[0]!=0xFFFFFFFFU)return 5;
 if(!sosos::font::cache_entry_can_serve(10U,20U,0U)||
    sosos::font::cache_entry_can_serve(10U,20U,1U)||
    !sosos::font::cache_entry_can_serve(10U,10U,1U))return 18;
 sosos::font::RequestIdSequence sequence{UINT32_MAX};
 if(sequence.take()!=UINT32_MAX||sequence.take()!=1U||sequence.take()!=2U)return 16;
 sosos::font::RequestIdSequence zero_sequence{0U};
 if(zero_sequence.take()!=1U||zero_sequence.take()!=2U)return 17;
 sosos::font::LookupRequest request{};
 request.header={sosos::service::kProtocolVersion,sosos::font::kServiceId,
  static_cast<uint16_t>(sosos::font::Operation::Lookup),1U,
  static_cast<uint32_t>(sizeof(request)-sizeof(request.header)),0};
 request.response_endpoint=1U;request.codepoint='A';
 if(!sosos::font::valid_lookup(request))return 6;
 request.reserved=1U;if(sosos::font::valid_lookup(request))return 7;
 if(ArabicFont_Amiri16.glyphCount!=262U||ArabicFont_Amiri16.bpp!=4U||
    ArabicFont_Amiri16.glyphs==nullptr||ArabicFont_Amiri16.bitmap==nullptr)return 8;
 auto has_glyph=[](uint16_t cp) noexcept {
  uint32_t low=0U,high=ArabicFont_Amiri16.glyphCount;
  while(low<high){const uint32_t mid=low+(high-low)/2U;const uint16_t candidate=ArabicFont_Amiri16_glyphs[mid].codepoint;
   if(candidate==cp)return true;if(candidate<cp)low=mid+1U;else high=mid;}
  return false;
 };
 if(!has_glyph(0x0041U)||!has_glyph(0xFE91U)||!has_glyph(0xFEFCU)||!has_glyph(0x0020U))return 9;
 for(uint32_t i=0U;i<ArabicFont_Amiri16.glyphCount;++i){
  const ArabicGlyph& item=ArabicFont_Amiri16_glyphs[i];
  if(item.width>32U||item.height>32U||item.xAdvance>64U)return 10;
  if(i!=0U&&ArabicFont_Amiri16_glyphs[i-1U].codepoint>=item.codepoint)return 11;
  const uint32_t source_bytes=(static_cast<uint32_t>(item.width)*item.height+1U)/2U;
  if(item.bitmapIndex>sizeof(ArabicFont_Amiri16_bitmap)||
     source_bytes>sizeof(ArabicFont_Amiri16_bitmap)-item.bitmapIndex)return 12;
 }
 request.reserved=0U;
 request.header.operation=static_cast<uint16_t>(sosos::font::Operation::Release);
 request.response_endpoint=0U;request.codepoint=31U;
 if(!sosos::font::valid_release(request))return 13;
 sosos::font::LeaseTable<2U> leases{};
 if(!leases.acquire(7U,11U,3U)||!leases.acquire(7U,12U,3U))return 19;
 if(leases.acquire(7U,11U,4U)||leases.release(8U,11U,3U)||
    leases.release(7U,11U,4U))return 20;
 if(!leases.release(7U,11U,3U)||leases.release(7U,11U,3U)||
    !leases.acquire(8U,11U,3U)||!leases.release(8U,11U,3U))return 21;
 if(!leases.release(7U,12U,3U))return 23;
 if(!leases.acquire(7U,13U,1U)||!leases.acquire(7U,14U,2U)||
    leases.acquire(7U,15U,3U))return 22;
 sosos::font::LeaseTable<4U> crashed_client{};
 if(!crashed_client.acquire(41U,1U,2U)||!crashed_client.acquire(41U,2U,2U)||
    !crashed_client.acquire(41U,3U,7U)||!crashed_client.acquire(42U,4U,9U))return 24;
 uint16_t recovered_slots[4U]{};uint32_t recovered_count=0U;
 if(crashed_client.release_owner(41U,recovered_slots,1U,&recovered_count))return 25;
 if(!crashed_client.release_owner(41U,recovered_slots,4U,&recovered_count)||recovered_count!=3U||
    recovered_slots[0]!=2U||recovered_slots[1]!=2U||recovered_slots[2]!=7U)return 26;
 if(!crashed_client.release(42U,4U,9U)||!crashed_client.release_owner(41U,recovered_slots,4U,&recovered_count)||
    recovered_count!=0U)return 27;
 request.codepoint=32U;if(sosos::font::valid_release(request))return 14;
 request.header.operation=static_cast<uint16_t>(sosos::font::Operation::Lookup);
 request.response_endpoint=1U;request.codepoint=0xD800U;
 if(sosos::font::valid_lookup(request))return 15;
 std::cout<<"PASS: Amiri16 Latin/Arabic glyph asset, font IPC protocol, and PSF2 parsing\n";
 return EXIT_SUCCESS;
}

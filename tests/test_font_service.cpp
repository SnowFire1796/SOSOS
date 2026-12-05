#include "sosos/psf2_font.hpp"
#include "sosos/font_service_protocol.hpp"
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
 sosos::font::LookupRequest request{};
 request.header={sosos::service::kProtocolVersion,sosos::font::kServiceId,
  static_cast<uint16_t>(sosos::font::Operation::Lookup),1U,
  static_cast<uint32_t>(sizeof(request)-sizeof(request.header)),0};
 request.response_endpoint=1U;request.codepoint='A';
 if(!sosos::font::valid_lookup(request))return 6;
 request.reserved=1U;if(sosos::font::valid_lookup(request))return 7;
 std::cout<<"PASS: PSF2 Unicode cmap lookup and bitmap glyph rendering\n";
 return EXIT_SUCCESS;
}

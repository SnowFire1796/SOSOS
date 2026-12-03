#include "sosos/graphics_format.hpp"
#include <cstdlib>
#include <iostream>
int main(){using namespace sosos::graphics;
 const FramebufferInfo m{0xE0000000ULL,4096U,1024U,768U,32U,8U,16U,8U,8U,8U,0U};
 if(!valid_framebuffer(m))return 1;
 if(pack_rgb(m,255U,0U,0U)!=0x00FF0000U)return 2;
 if(pack_rgb(m,0U,255U,0U)!=0x0000FF00U)return 3;
 if(pack_rgb(m,0U,0U,255U)!=0x000000FFU)return 4;
 FramebufferInfo b=m;b.pitch=100U;if(valid_framebuffer(b))return 5;
 b=m;b.address=0U;if(valid_framebuffer(b))return 6;
 b=m;b.width=8192U;if(valid_framebuffer(b))return 7;
 b=m;b.green_field_position=16U;if(valid_framebuffer(b))return 8;
 b=m;b.bits_per_pixel=24U;if(valid_framebuffer(b))return 9;
 Rect r{};if(!clip_rect({-10,-5,40U,30U},100U,80U,&r)||r.x!=0||r.y!=0||r.width!=30U||r.height!=25U)return 10;
 if(clip_rect({110,0,10U,10U},100U,80U,&r))return 11;
 if(clip_rect({0,0,0U,10U},100U,80U,&r))return 12;
 std::cout<<"PASS: framebuffer validation, RGB packing, and clipping\n";return EXIT_SUCCESS;}

#include "sosos/software_renderer.hpp"
#include <cstdlib>
#include <iostream>
int main(){using namespace sosos::render;
 uint32_t pixels[64U*48U]{};Surface s{pixels,64U*48U,64U,48U,64U};
 if(!valid_surface(s))return 1;
 if(!fill_rect(s,{-5,-5,20U,20U},0xFFFF0000U))return 2;
 if(pixels[0]!=0xFFFF0000U||pixels[15U*64U+15U]!=0U)return 3;
 if(!blend_rect(s,{0,0,1U,1U},0x800000FFU))return 4;
 if(pixels[0]!=0xFF7F0080U)return 5;
 if(!draw_line(s,0,0,10,10,0xFFFFFFFFU)||pixels[5U*64U+5U]!=0xFFFFFFFFU)return 6;
 if(!draw_text(s,1,20,"SOSOS",0xFFFFFFFFU,1U)||pixels[20U*64U+2U]!=0xFFFFFFFFU)return 7;
 Surface invalid=s;invalid.capacity_pixels=10U;if(valid_surface(invalid))return 8;
 if(fill_rect(s,{100,100,10U,10U},0U))return 9;
 if(draw_line(s,-1,0,4,4,0U))return 10;
 std::cout<<"PASS: bounded software surface rendering, alpha blend, line, and glyphs\n";
 return EXIT_SUCCESS;}

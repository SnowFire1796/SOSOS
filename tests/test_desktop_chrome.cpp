#include "sosos/desktop_chrome.hpp"
int main(){
 using namespace sosos;
 uint32_t pixels[320U*200U]{};
 render::Surface surface{pixels,320U*200U,320U,200U,320U};
 const auto theme=desktop_env::default_dark_theme();
 if(!desktop_env::draw_window_chrome(surface,{10,10,280U,170U},"Terminal",true,false,theme))return 1;
 if(pixels[10U*320U+10U]!=theme.colors.border)return 2;
 if(pixels[11U*320U+11U]!=theme.colors.accent)return 3;
 if(pixels[45U*320U+20U]!=theme.colors.surface)return 4;
 if(desktop_env::draw_window_chrome(surface,{300,190,40U,30U},"Bad",true,false,theme))return 5;
 if(desktop_env::draw_window_chrome(surface,{0,0,100U,60U},"Small",true,false,theme))return 6;
 auto invalid=theme;invalid.ui_scale_percent=300U;
 if(desktop_env::draw_window_chrome(surface,{0,0,280U,170U},"Bad",true,false,invalid))return 7;
 return 0;
}

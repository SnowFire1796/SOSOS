#ifndef SOSOS_DESKTOP_CHROME_HPP
#define SOSOS_DESKTOP_CHROME_HPP
#include "sosos/software_renderer.hpp"
#include "sosos/desktop_environment.hpp"
#include <stdint.h>
namespace sosos::desktop_env {
struct ChromeMetrics {
    uint16_t title_height;
    uint16_t border_width;
    uint16_t button_width;
    uint16_t button_height;
};
constexpr ChromeMetrics default_chrome_metrics() noexcept { return {30U,1U,28U,22U}; }
inline bool draw_window_chrome(render::Surface& target,render::Rect bounds,
                               const char* title,bool focused,bool maximized,
                               const Theme& theme) noexcept {
    if(!render::valid_surface(target)||title==nullptr||!valid_theme(theme)||
       bounds.x<0||bounds.y<0||bounds.width<180U||bounds.height<80U)return false;
    const int64_t right=static_cast<int64_t>(bounds.x)+bounds.width;
    const int64_t bottom=static_cast<int64_t>(bounds.y)+bounds.height;
    if(right>target.width||bottom>target.height)return false;
    const uint32_t title_color=focused?theme.colors.accent:theme.colors.surface_alt;
    const uint32_t title_height=default_chrome_metrics().title_height;
    if(!render::fill_rect(target,bounds,theme.colors.border)||
       !render::fill_rect(target,{bounds.x+1,bounds.y+1,bounds.width-2U,bounds.height-2U},theme.colors.surface)||
       !render::fill_rect(target,{bounds.x+1,bounds.y+1,bounds.width-2U,title_height},title_color))
        return false;
    const uint32_t button_w=default_chrome_metrics().button_width;
    const uint32_t button_h=default_chrome_metrics().button_height;
    const int32_t button_y=bounds.y+4;
    const int32_t close_x=static_cast<int32_t>(right)-static_cast<int32_t>(button_w)-4;
    const int32_t max_x=close_x-static_cast<int32_t>(button_w)-2;
    const int32_t min_x=max_x-static_cast<int32_t>(button_w)-2;
    if(!render::fill_rect(target,{min_x,button_y,button_w,button_h},theme.colors.surface_alt)||
       !render::fill_rect(target,{max_x,button_y,button_w,button_h},theme.colors.surface_alt)||
       !render::fill_rect(target,{close_x,button_y,button_w,button_h},theme.colors.danger)||
       !render::draw_text(target,bounds.x+10,bounds.y+11,title,theme.colors.text,1U))
        return false;
    const int32_t icon_y=button_y+8;
    (void)render::draw_line(target,min_x+9,icon_y,min_x+18,icon_y,theme.colors.text);
    if(maximized){
        (void)render::draw_line(target,max_x+8,button_y+5,max_x+19,button_y+5,theme.colors.text);
        (void)render::draw_line(target,max_x+8,button_y+15,max_x+19,button_y+15,theme.colors.text);
        (void)render::draw_line(target,max_x+8,button_y+5,max_x+8,button_y+15,theme.colors.text);
        (void)render::draw_line(target,max_x+19,button_y+5,max_x+19,button_y+15,theme.colors.text);
    }else{
        (void)render::draw_line(target,max_x+9,button_y+6,max_x+18,button_y+6,theme.colors.text);
        (void)render::draw_line(target,max_x+9,button_y+15,max_x+18,button_y+15,theme.colors.text);
        (void)render::draw_line(target,max_x+9,button_y+6,max_x+9,button_y+15,theme.colors.text);
        (void)render::draw_line(target,max_x+18,button_y+6,max_x+18,button_y+15,theme.colors.text);
    }
    (void)render::draw_line(target,close_x+9,button_y+6,close_x+18,button_y+15,0xFFFFFFFFU);
    (void)render::draw_line(target,close_x+18,button_y+6,close_x+9,button_y+15,0xFFFFFFFFU);
    return true;
}
} // namespace sosos::desktop_env
#endif

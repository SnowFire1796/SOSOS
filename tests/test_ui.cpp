#include "sosos/ui.hpp"
#include <cstdlib>
#include <iostream>
int main(){using namespace sosos::ui;
 const LayoutItem a[]={{100U,1U,80U},{80U,2U,60U},{40U,1U,40U}};Rect o[3]{};
 if(!layout(a,3U,{0,0,600U,100U},LayoutAxis::Horizontal,10U,o))return 1;
 if(o[0].x!=0||o[0].width!=190U||o[1].x!=200||o[1].width!=260U||o[2].x!=470||o[2].width!=130U)return 2;
 const LayoutItem bad[]={{90U,0U,90U},{90U,0U,90U}};
 if(layout(bad,2U,{0,0,100U,40U},LayoutAxis::Horizontal,8U,o))return 3;
 const LayoutItem v[]={{20U,1U,10U},{20U,1U,10U}};
 if(!layout(v,2U,{4,8,80U,100U},LayoutAxis::Vertical,4U,o))return 4;
 if(o[0].x!=4||o[0].y!=8||o[0].height!=48U||o[1].y!=60||o[1].height!=48U)return 5;
 std::cout<<"PASS: UI framework deterministic row/column layout\n";return EXIT_SUCCESS;}

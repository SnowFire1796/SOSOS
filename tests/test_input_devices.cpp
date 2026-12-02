#include "sosos/input_devices.hpp"
#include <cstdlib>
#include <iostream>
int main(){using namespace sosos::input;
 PointerEvent e{kPointerEventVersion,DeviceClass::Pen,PointerPhase::Down,1U,7U,120<<16,240<<16,512U,12,-8,0U};
 if(!valid_pointer_event(e))return 1;e.reserved=1U;if(valid_pointer_event(e))return 2;
 e.reserved=0U;e.device=DeviceClass::Keyboard;if(valid_pointer_event(e))return 3;
 e.device=DeviceClass::Touchscreen;e.tilt_x=1;if(valid_pointer_event(e))return 4;
 e.tilt_x=0;e.pressure=1025U;if(valid_pointer_event(e))return 5;
 e.device=DeviceClass::Mouse;e.pressure=0U;e.tilt_y=0;if(!valid_pointer_event(e))return 6;
 std::cout<<"PASS: normalized mouse, touch, and pen event contract\n";return EXIT_SUCCESS;}

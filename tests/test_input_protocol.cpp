#include "sosos/input_protocol.hpp"
#include <cstdlib>
int main() {
 using namespace sosos::input;
 const InputEvent key{kEventVersion,EventType::Key,static_cast<uint8_t>('a'),0U,0U,0,0};
 const InputEvent backspace{kEventVersion,EventType::Key,8U,0U,0U,0,0};
 const InputEvent mouse{kEventVersion,EventType::Mouse,0U,3U,0U,-12,7};
 if(usb_mouse_y_to_screen_delta(1)==-1&&usb_mouse_y_to_screen_delta(-1)==1&&
    usb_mouse_y_to_screen_delta(0)==0&&
    usb_mouse_y_to_screen_delta(static_cast<int16_t>(-32767-1))==32767) {
 } else return EXIT_FAILURE;
 const InputEvent bad_type{kEventVersion,static_cast<EventType>(9U),0U,0U,0U,0,0};
 const InputEvent bad_reserved{kEventVersion,EventType::Mouse,0U,0U,1U,0,0};
 const InputEvent bad_key{kEventVersion,EventType::Key,1U,0U,0U,0,0};
 if(!valid(key)||!valid(backspace)||!valid(mouse)||valid(bad_type)||valid(bad_reserved)||valid(bad_key))
  return EXIT_FAILURE;
 return EXIT_SUCCESS;
}

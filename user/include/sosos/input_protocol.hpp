#ifndef SOSOS_INPUT_PROTOCOL_HPP
#define SOSOS_INPUT_PROTOCOL_HPP
#include <stdint.h>
namespace sosos::input {
inline constexpr uint32_t kEventVersion=1U;
enum class EventType:uint8_t { Key=1U,Mouse=2U };
// Mouse deltas use screen coordinates: positive X is right and positive Y is down.
// USB HID mouse Y is upward-positive, so convert it at the hardware boundary.
constexpr int16_t usb_mouse_y_to_screen_delta(int16_t usb_delta_y) noexcept {
    if (usb_delta_y == static_cast<int16_t>(-32767 - 1))
        return static_cast<int16_t>(32767);
    return static_cast<int16_t>(-static_cast<int32_t>(usb_delta_y));
}
struct InputEvent {
 uint32_t version;
 EventType type;
 uint8_t ascii;
 uint8_t buttons;
 uint8_t reserved;
 int16_t delta_x;
 int16_t delta_y;
};
constexpr bool valid(const InputEvent& event) noexcept {
 if(event.version!=kEventVersion||event.reserved!=0U)return false;
 if(event.type==EventType::Key)
  return event.buttons==0U&&event.delta_x==0&&event.delta_y==0&&
   ((event.ascii>=32U&&event.ascii<=126U)||event.ascii==8U||event.ascii==9U||event.ascii==10U);
 if(event.type==EventType::Mouse)
  return event.ascii==0U&&(event.buttons&0xF8U)==0U;
 return false;
}
static_assert(sizeof(InputEvent)==12U);
}
#endif

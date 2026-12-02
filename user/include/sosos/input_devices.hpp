#ifndef SOSOS_INPUT_DEVICES_HPP
#define SOSOS_INPUT_DEVICES_HPP
#include <stdint.h>
namespace sosos::input {
enum class DeviceClass:uint8_t{Keyboard=1U,Mouse=2U,Touchscreen=3U,Pen=4U,Gamepad=5U};
enum class PointerPhase:uint8_t{Hover=1U,Down=2U,Move=3U,Up=4U,Cancel=5U};
struct PointerEvent{uint32_t version;DeviceClass device;PointerPhase phase;uint16_t buttons;
 uint32_t pointer_id;int32_t x_16_16;int32_t y_16_16;uint16_t pressure;int16_t tilt_x;int16_t tilt_y;uint16_t reserved;};
inline constexpr uint32_t kPointerEventVersion=1U;
constexpr bool valid_pointer_event(const PointerEvent& e) noexcept {
 return e.version==kPointerEventVersion&&(e.device==DeviceClass::Mouse||e.device==DeviceClass::Touchscreen||e.device==DeviceClass::Pen)&&
  (e.phase>=PointerPhase::Hover&&e.phase<=PointerPhase::Cancel)&&e.reserved==0U&&
  (e.device==DeviceClass::Pen||(e.tilt_x==0&&e.tilt_y==0))&&
  (e.device==DeviceClass::Mouse||e.pressure<=1024U);
}
static_assert(sizeof(PointerEvent)==28U);
}
#endif

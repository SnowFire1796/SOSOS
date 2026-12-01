#ifndef SOSOS_INPUT_PROTOCOL_HPP
#define SOSOS_INPUT_PROTOCOL_HPP
#include <stdint.h>
namespace sosos::input {
inline constexpr uint32_t kEventVersion=1U;
struct KeyEvent { uint32_t version;uint8_t ascii;uint8_t reserved[3]; };
constexpr bool valid(const KeyEvent& event) noexcept {
 return event.version==kEventVersion&&event.reserved[0]==0U&&
        event.reserved[1]==0U&&event.reserved[2]==0U&&
        ((event.ascii>=32U&&event.ascii<=126U)||event.ascii==8U||
         event.ascii==9U||event.ascii==10U);
}
static_assert(sizeof(KeyEvent)==8U);
}
#endif

#include "sosos/runtime.hpp"
#include <stdint.h>
extern "C" int64_t user_main(uint64_t,const char* const*,const char* const*) noexcept {
 static constexpr char message[]="SOSOS: PASS: disk-loaded sample application executed\\n";
 (void)sosos::user::console_write(message,static_cast<uint32_t>(sizeof(message)-1U));
 return 0;
}

#include "sosos/runtime.hpp"
extern "C" [[noreturn]] void _start() noexcept {
 static constexpr char message[]="SOSOS: Ring 3 console service started\n";
 const auto written=sosos::user::console_write(message,static_cast<uint32_t>(sizeof(message)-1U));
 sosos::user::exit(written.ok()?0:1);
}

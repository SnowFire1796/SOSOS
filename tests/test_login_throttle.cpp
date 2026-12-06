#include "sosos/login_throttle.hpp"
#include <cstdlib>
#include <iostream>
int main() {
    using namespace sosos::identity;
    LoginThrottle state{};
    if (record_login_failure(nullptr) != 0U) return 1;
    if (record_login_failure(&state) != 64U || state.consecutive_failures != 1U) return 2;
    if (record_login_failure(&state) != 128U) return 3;
    if (record_login_failure(&state) != 256U) return 4;
    for (uint32_t i = 0U; i < 32U; ++i)
        if (record_login_failure(&state) != kLoginThrottleMaxYields) return 5;
    if (state.consecutive_failures != 35U) return 6;
    record_login_success(&state);
    if (state.consecutive_failures != 0U || record_login_failure(&state) != 64U) return 7;
    std::cout << "PASS: bounded exponential login-failure throttling and success reset\n";
    return EXIT_SUCCESS;
}

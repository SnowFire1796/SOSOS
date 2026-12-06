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
    if (record_login_failure(&state) != 512U) return 5;
    if (record_login_failure(&state) != 1024U) return 6;
    if (record_login_failure(&state) != 2048U) return 7;
    for (uint32_t i = 0U; i < 29U; ++i)
        if (record_login_failure(&state) != kLoginThrottleMaxYields) return 8;
    if (state.consecutive_failures != 35U) return 9;
    record_login_success(&state);
    if (state.consecutive_failures != 0U || record_login_failure(&state) != 64U) return 10;
    LoginThrottleTable<3U> per_account{};
    if (record_login_failure(&per_account, 7U) != 64U ||
        record_login_failure(&per_account, 8U) != 64U ||
        record_login_failure(&per_account, 7U) != 128U ||
        record_login_failure(&per_account, 0U) != 64U) return 11;
    record_login_success(&per_account, 8U);
    if (record_login_failure(&per_account, 8U) != 64U ||
        record_login_failure(&per_account, 7U) != 256U) return 12;
    if (record_login_failure(&per_account, 9U) != kLoginThrottleMaxYields) return 13;
    record_login_success(&per_account, 7U);
    if (record_login_failure(&per_account, 7U) != 64U) return 14;
    std::cout << "PASS: bounded exponential login-failure throttling and success reset\n";
    return EXIT_SUCCESS;
}

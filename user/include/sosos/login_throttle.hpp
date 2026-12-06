#ifndef SOSOS_LOGIN_THROTTLE_HPP
#define SOSOS_LOGIN_THROTTLE_HPP
#include <stdint.h>

namespace sosos::identity {
struct LoginThrottle {
    uint32_t consecutive_failures;
};

inline constexpr uint32_t kLoginThrottleBaseYields = 64U;
inline constexpr uint32_t kLoginThrottleMaxYields = 4096U;
inline constexpr uint32_t kLoginThrottleMaxExponent = 6U;

constexpr uint32_t record_login_failure(LoginThrottle* state) noexcept {
    if (state == nullptr) return 0U;
    if (state->consecutive_failures < UINT32_MAX) ++state->consecutive_failures;
    uint32_t exponent = state->consecutive_failures == 0U ? 0U : state->consecutive_failures - 1U;
    if (exponent > kLoginThrottleMaxExponent) exponent = kLoginThrottleMaxExponent;
    const uint32_t delay = kLoginThrottleBaseYields << exponent;
    return delay > kLoginThrottleMaxYields ? kLoginThrottleMaxYields : delay;
}

constexpr void record_login_success(LoginThrottle* state) noexcept {
    if (state != nullptr) state->consecutive_failures = 0U;
}
}
#endif

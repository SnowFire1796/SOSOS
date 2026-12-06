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

template<uint32_t Capacity>
struct LoginThrottleTable {
    struct Entry {
        uint32_t account_id;
        LoginThrottle state;
        bool used;
    };
    Entry entries[Capacity]{};

    constexpr LoginThrottle* find(uint32_t account_id) noexcept {
        for (auto& entry : entries)
            if (entry.used && entry.account_id == account_id) return &entry.state;
        return nullptr;
    }

    constexpr LoginThrottle* find_or_create(uint32_t account_id) noexcept {
        if (LoginThrottle* existing = find(account_id)) return existing;
        for (auto& entry : entries) {
            if (!entry.used) {
                entry = {account_id, {}, true};
                return &entry.state;
            }
        }
        return nullptr;
    }
};

template<uint32_t Capacity>
constexpr uint32_t record_login_failure(LoginThrottleTable<Capacity>* table,
                                        uint32_t account_id) noexcept {
    if (table == nullptr) return kLoginThrottleMaxYields;
    LoginThrottle* state = table->find_or_create(account_id);
    return state == nullptr ? kLoginThrottleMaxYields : record_login_failure(state);
}

template<uint32_t Capacity>
constexpr void record_login_success(LoginThrottleTable<Capacity>* table,
                                    uint32_t account_id) noexcept {
    if (table != nullptr) record_login_success(table->find(account_id));
}
}
#endif

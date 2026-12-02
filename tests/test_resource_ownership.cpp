#include "sosos/resource_ownership.hpp"
#include <cassert>
#include <cstdint>

int main() {
    uint64_t frame = 0x12345000ULL;
    uint32_t attempts = 0U;
    const auto fail_once = [&attempts](uint64_t value) noexcept {
        ++attempts;
        return value == 0x12345000ULL && attempts > 1U;
    };
    assert(!sosos::resource_detail::release_owned(frame, fail_once));
    assert(frame == 0x12345000ULL);
    assert(sosos::resource_detail::release_owned(frame, fail_once));
    assert(frame == 0U && attempts == 2U);

    uint64_t empty = 0U;
    const auto must_not_run = [](uint64_t) noexcept { return false; };
    assert(sosos::resource_detail::release_owned(empty, must_not_run));
    assert(empty == 0U);
}

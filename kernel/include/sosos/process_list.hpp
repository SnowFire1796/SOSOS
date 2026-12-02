#ifndef SOSOS_PROCESS_LIST_HPP
#define SOSOS_PROCESS_LIST_HPP
#include <stdint.h>

namespace sosos::process_detail {
template <typename IsChild, typename PidAt>
bool collect_children(uint32_t slot_count, uint32_t parent_pid,
                      uint32_t* output, uint32_t capacity,
                      uint32_t* copied, uint32_t* total,
                      IsChild is_child, PidAt pid_at) noexcept {
    if (parent_pid == 0U || copied == nullptr || total == nullptr ||
        (capacity != 0U && output == nullptr)) return false;
    uint32_t found = 0U;
    uint32_t written = 0U;
    for (uint32_t i = 0U; i < slot_count; ++i) {
        if (!is_child(i, parent_pid)) continue;
        if (written < capacity) output[written++] = pid_at(i);
        ++found;
    }
    *copied = written;
    *total = found;
    return true;
}
}
#endif

#include "sosos/process_list.hpp"
#include <cassert>
#include <cstdint>

struct Slot { uint32_t parent; uint32_t pid; bool used; };
int main() {
    using sosos::process_detail::collect_children;
    const Slot slots[] = {
        {7U, 101U, true}, {7U, 102U, true}, {8U, 201U, true},
        {7U, 103U, false}, {7U, 104U, true}, {7U, 105U, true},
        {7U, 106U, true}, {8U, 202U, true}, {7U, 107U, true}
    };
    const auto is_child = [&slots](uint32_t i, uint32_t parent) noexcept {
        return slots[i].used && slots[i].parent == parent;
    };
    const auto pid_at = [&slots](uint32_t i) noexcept { return slots[i].pid; };

    uint32_t copied = 99U, total = 99U;
    assert(collect_children(9U, 7U, nullptr, 0U, &copied, &total, is_child, pid_at));
    assert(copied == 0U && total == 7U);

    uint32_t short_ids[4U]{};
    assert(collect_children(9U, 7U, short_ids, 4U, &copied, &total, is_child, pid_at));
    assert(copied == 4U && total == 7U);
    assert(short_ids[0] == 101U && short_ids[1] == 102U &&
           short_ids[2] == 104U && short_ids[3] == 105U);

    uint32_t all_ids[8U]{};
    assert(collect_children(9U, 7U, all_ids, 8U, &copied, &total, is_child, pid_at));
    assert(copied == 7U && total == 7U && all_ids[6] == 107U);

    assert(collect_children(9U, 8U, nullptr, 0U, &copied, &total, is_child, pid_at));
    assert(copied == 0U && total == 2U);
    assert(!collect_children(9U, 0U, nullptr, 0U, &copied, &total, is_child, pid_at));
    assert(!collect_children(9U, 7U, nullptr, 1U, &copied, &total, is_child, pid_at));
}

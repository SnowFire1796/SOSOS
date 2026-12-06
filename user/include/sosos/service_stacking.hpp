#ifndef SOSOS_SERVICE_STACKING_HPP
#define SOSOS_SERVICE_STACKING_HPP

#include <stdint.h>

namespace sosos::service {

template <uint32_t Capacity>
class StackingOrder {
    static_assert(Capacity > 0U && Capacity <= 256U);
public:
    struct Entry { uint32_t key; uint32_t order; uint8_t active; uint8_t reserved[3]; };

    constexpr StackingOrder() noexcept : entries_{}, next_order_(1ULL) {}

    bool acquire(uint32_t key, uint32_t* order_out) noexcept {
        if (key == 0U || order_out == nullptr || find(key) != nullptr) return false;
        Entry* free_entry = nullptr;
        for (Entry& entry : entries_) {
            if (entry.active == 0U) { free_entry = &entry; break; }
        }
        if (free_entry == nullptr) return false;
        if (next_order_ > UINT32_MAX && !compact()) return false;
        const uint32_t order = static_cast<uint32_t>(next_order_++);
        *free_entry = {key, order, 1U, {0U, 0U, 0U}};
        *order_out = order;
        return true;
    }

    bool release(uint32_t key) noexcept {
        Entry* entry = find(key);
        if (entry == nullptr) return false;
        *entry = {};
        return true;
    }

    uint32_t order_of(uint32_t key) const noexcept {
        for (const Entry& entry : entries_)
            if (entry.active != 0U && entry.key == key) return entry.order;
        return 0U;
    }

    uint32_t count() const noexcept {
        uint32_t result = 0U;
        for (const Entry& entry : entries_) if (entry.active != 0U) ++result;
        return result;
    }

private:
    Entry entries_[Capacity];
    uint64_t next_order_;

    Entry* find(uint32_t key) noexcept {
        for (Entry& entry : entries_)
            if (entry.active != 0U && entry.key == key) return &entry;
        return nullptr;
    }

    bool compact() noexcept {
        uint32_t ordered[Capacity]{};
        uint32_t count = 0U;
        for (uint32_t i = 0U; i < Capacity; ++i)
            if (entries_[i].active != 0U) ordered[count++] = i;
        for (uint32_t i = 1U; i < count; ++i) {
            const uint32_t key = ordered[i];
            uint32_t j = i;
            while (j > 0U && entries_[ordered[j - 1U]].order > entries_[key].order) {
                ordered[j] = ordered[j - 1U];
                --j;
            }
            ordered[j] = key;
        }
        for (uint32_t i = 0U; i < count; ++i) entries_[ordered[i]].order = i + 1U;
        next_order_ = static_cast<uint64_t>(count) + 1ULL;
        return next_order_ <= UINT32_MAX;
    }
};

} // namespace sosos::service

#endif

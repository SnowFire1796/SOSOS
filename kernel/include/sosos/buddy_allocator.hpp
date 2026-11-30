#ifndef SOSOS_BUDDY_ALLOCATOR_HPP
#define SOSOS_BUDDY_ALLOCATOR_HPP

#include <stdint.h>

namespace sosos::memory {

class BuddyAllocator {
public:
    static constexpr uint32_t kPageSize = 4096U;
    static constexpr uint8_t kMaximumOrder = 20U;
    static constexpr uint32_t kInvalidPage = UINT32_MAX;

    bool initialize(uint8_t* states, uint8_t* backing, uint32_t first_page,
                    uint32_t page_count, uint8_t maximum_order) noexcept {
        if (states == nullptr || backing == nullptr || page_count == 0U ||
            maximum_order > kMaximumOrder ||
            first_page > UINT32_MAX - page_count ||
            static_cast<uint64_t>(page_count) > (1ULL << maximum_order) ||
            (first_page & ((1U << maximum_order) - 1U)) != 0U ||
            (reinterpret_cast<uintptr_t>(backing) & (kPageSize - 1U)) != 0U) {
            return false;
        }
        const uintptr_t backing_begin = reinterpret_cast<uintptr_t>(backing);
        const uintptr_t backing_bytes = static_cast<uintptr_t>(page_count) * kPageSize;
        const uintptr_t states_begin = reinterpret_cast<uintptr_t>(states);
        const uintptr_t states_bytes = static_cast<uintptr_t>(page_count);
        if (backing_begin > UINTPTR_MAX - backing_bytes ||
            states_begin > UINTPTR_MAX - states_bytes) return false;
        const uintptr_t backing_end = backing_begin + backing_bytes;
        const uintptr_t states_end = states_begin + states_bytes;
        if (states_begin < backing_end && backing_begin < states_end) return false;
        states_ = states;
        backing_ = backing;
        first_page_ = first_page;
        end_page_ = first_page + page_count;
        maximum_order_ = maximum_order;
        free_pages_ = 0U;
        for (uint32_t i = 0U; i <= kMaximumOrder; ++i) heads_[i] = kInvalidPage;
        for (uint32_t i = 0U; i < page_count; ++i) states_[i] = 0U;
        initialized_ = true;
        return true;
    }

    bool add_free_page(uint32_t page) noexcept {
        if (!contains(page) || state(page) != 0U) return false;
        insert_and_merge(page, 0U);
        ++free_pages_;
        return true;
    }

    bool add_free_range(uint32_t first, uint32_t count) noexcept {
        if (!initialized_ || count == 0U || first < first_page_ ||
            first > end_page_ || count > end_page_ - first) return false;
        for (uint32_t i = 0U; i < count; ++i) {
            if (state(first + i) != 0U) return false;
        }
        for (uint32_t i = 0U; i < count; ++i) {
            insert_and_merge(first + i, 0U);
            ++free_pages_;
        }
        return true;
    }

    uint32_t allocate(uint8_t order) noexcept {
        return allocate_below(order, end_page_);
    }

    uint32_t allocate_below(uint8_t order, uint32_t end_exclusive) noexcept {
        if (!initialized_ || order > maximum_order_) return kInvalidPage;
        if (end_exclusive > end_page_) end_exclusive = end_page_;
        if (end_exclusive <= first_page_ ||
            (1U << order) > end_exclusive - first_page_) return kInvalidPage;
        for (uint8_t found = order; found <= maximum_order_; ++found) {
            uint32_t page = heads_[found];
            while (page != kInvalidPage) {
                const uint32_t next = links(page)->next;
                if (page < end_exclusive && (1U << order) <= end_exclusive - page) {
                    remove(page, found);
                    while (found > order) {
                        --found;
                        insert(page + (1U << found), found);
                    }
                    mark_allocated(page, order);
                    free_pages_ -= (1U << order);
                    return page;
                }
                page = next;
            }
        }
        return kInvalidPage;
    }

    bool release(uint32_t page, uint8_t order) noexcept {
        if (!initialized_ || order > maximum_order_ || !contains(page) ||
            (page & ((1U << order) - 1U)) != 0U ||
            (1ULL << order) > static_cast<uint64_t>(end_page_ - page) ||
            state(page) != static_cast<uint8_t>(0x80U | order)) return false;
        const uint32_t count = 1U << order;
        for (uint32_t i = 1U; i < count; ++i) {
            if (state(page + i) != 0xC0U) return false;
        }
        for (uint32_t i = 0U; i < count; ++i) set_state(page + i, 0U);
        insert_and_merge(page, order);
        free_pages_ += count;
        return true;
    }

    bool is_allocated(uint32_t page, uint8_t order) const noexcept {
        return initialized_ && order <= maximum_order_ && contains(page) &&
               (page & ((1U << order) - 1U)) == 0U &&
               state(page) == static_cast<uint8_t>(0x80U | order);
    }

    uint32_t free_pages() const noexcept { return free_pages_; }
    uint32_t first_page() const noexcept { return first_page_; }
    uint32_t end_page() const noexcept { return end_page_; }
    bool contains(uint32_t page) const noexcept {
        return initialized_ && page >= first_page_ && page < end_page_;
    }
    uint8_t* page_address(uint32_t page) noexcept {
        if (!contains(page)) return nullptr;
        return backing_ + (static_cast<uint64_t>(page - first_page_) * kPageSize);
    }
    bool contains_address(const void* pointer) const noexcept {
        if (!initialized_ || pointer == nullptr) return false;
        const uintptr_t address = reinterpret_cast<uintptr_t>(pointer);
        const uintptr_t begin = reinterpret_cast<uintptr_t>(backing_);
        const uintptr_t end = begin + (static_cast<uintptr_t>(end_page_ - first_page_) * kPageSize);
        return address >= begin && address < end;
    }

private:
    struct Links { uint32_t next; uint32_t previous; };
    uint8_t* states_ = nullptr;
    uint8_t* backing_ = nullptr;
    uint32_t first_page_ = 0U;
    uint32_t end_page_ = 0U;
    uint32_t free_pages_ = 0U;
    uint8_t maximum_order_ = 0U;
    bool initialized_ = false;
    uint32_t heads_[kMaximumOrder + 1U]{};

    uint8_t state(uint32_t page) const noexcept { return states_[page - first_page_]; }
    void set_state(uint32_t page, uint8_t value) noexcept {
        states_[page - first_page_] = value;
    }
    Links* links(uint32_t page) noexcept {
        return reinterpret_cast<Links*>(page_address(page));
    }
    void insert(uint32_t page, uint8_t order) noexcept {
        Links* node = links(page);
        node->previous = kInvalidPage;
        node->next = heads_[order];
        if (node->next != kInvalidPage) links(node->next)->previous = page;
        heads_[order] = page;
        const uint32_t count = 1U << order;
        set_state(page, static_cast<uint8_t>(order + 1U));
        for (uint32_t i = 1U; i < count; ++i) set_state(page + i, 0x40U);
    }
    void remove(uint32_t page, uint8_t order) noexcept {
        Links* node = links(page);
        if (node->previous == kInvalidPage) heads_[order] = node->next;
        else links(node->previous)->next = node->next;
        if (node->next != kInvalidPage) links(node->next)->previous = node->previous;
        node->next = kInvalidPage;
        node->previous = kInvalidPage;
        const uint32_t count = 1U << order;
        for (uint32_t i = 0U; i < count; ++i) set_state(page + i, 0U);
    }
    void mark_allocated(uint32_t page, uint8_t order) noexcept {
        const uint32_t count = 1U << order;
        set_state(page, static_cast<uint8_t>(0x80U | order));
        for (uint32_t i = 1U; i < count; ++i) set_state(page + i, 0xC0U);
    }
    void insert_and_merge(uint32_t page, uint8_t order) noexcept {
        while (order < maximum_order_) {
            const uint32_t buddy = page ^ (1U << order);
            if (buddy < first_page_ || buddy >= end_page_ ||
                state(buddy) != static_cast<uint8_t>(order + 1U)) break;
            remove(buddy, order);
            if (buddy < page) page = buddy;
            ++order;
        }
        insert(page, order);
    }
};

}
#endif

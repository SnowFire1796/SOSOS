#include "sosos/kernel.hpp"
#include "sosos/pmm_ranges.hpp"
#include "sosos/buddy_allocator.hpp"
#include "sosos/kernel_heap.hpp"

namespace sosos {
namespace {
struct InterruptGuard {
 bool restore;
 InterruptGuard() noexcept { uint64_t f; __asm__ volatile("pushfq; popq %0; cli":"=r"(f)::"memory"); restore=(f&(1ULL<<9U))!=0U; }
 ~InterruptGuard() noexcept { if(restore)__asm__ volatile("sti":::"memory"); }
};
constexpr uint64_t kMaxPhysical = memory::kPhysicalLimit;
constexpr uint64_t kPageCount = kMaxPhysical / memory::kPageSize;
constexpr uint64_t kBitmapBytes = kPageCount / 8U;
constexpr uint64_t kFirstAllocatablePage = 256U;
constexpr uint64_t kBuddyPhysicalLimit = memory::kPhysicalLimit;
constexpr uint8_t kBuddyMaximumOrder = 18U;
constexpr uint8_t kBuddyMinimumOrder = 10U;
memory::BuddyAllocator buddy;
memory::KernelHeap kernel_heap;
uint64_t buddy_arena_base = 0U;
uint32_t buddy_arena_pages = 0U;
bool buddy_ready = false;

uint8_t* bitmap = nullptr;
uint8_t* allocation_bitmap = nullptr;
uint64_t bitmap_storage_base = 0U;
uint64_t free_count = 0;
uint64_t search_hint = kFirstAllocatablePage;

void set_used(uint64_t page) noexcept {
    bitmap[page >> 3U] |= static_cast<uint8_t>(1U << (page & 7U));
}
void set_free(uint64_t page) noexcept {
    bitmap[page >> 3U] &= static_cast<uint8_t>(~(1U << (page & 7U)));
}
bool used(uint64_t page) noexcept {
    return (bitmap[page >> 3U] & static_cast<uint8_t>(1U << (page & 7U))) != 0U;
}
void set_allocated(uint64_t page) noexcept {
    allocation_bitmap[page >> 3U] |= static_cast<uint8_t>(1U << (page & 7U));
}
void clear_allocated(uint64_t page) noexcept {
    allocation_bitmap[page >> 3U] &= static_cast<uint8_t>(~(1U << (page & 7U)));
}
bool allocated(uint64_t page) noexcept {
    return (allocation_bitmap[page >> 3U] & static_cast<uint8_t>(1U << (page & 7U))) != 0U;
}

uint64_t find_bitmap_storage(const E820Entry* entries, uint32_t count) noexcept {
    if (entries == nullptr || count == 0U) return 0U;
    const uint64_t required = kBitmapBytes * 2U;
    for (uint32_t i = 0U; i < count; ++i) {
        const E820Entry& usable = entries[i];
        if (usable.type != 1U || (usable.attributes & 1U) == 0U ||
            usable.base >= kMaxPhysical) continue;
        uint64_t candidate = usable.base < 0x400000ULL ? 0x400000ULL : usable.base;
        if ((candidate & (memory::kPageSize - 1U)) != 0U) {
            candidate = (candidate + memory::kPageSize - 1U) &
                        ~(memory::kPageSize - 1U);
        }
        const uint64_t usable_end = memory::clamp_physical_end(
            usable.base, usable.length);
        while (candidate <= usable_end && required <= usable_end - candidate) {
            const uint64_t candidate_end = candidate + required;
            uint64_t skip_to = 0U;
            for (uint32_t j = 0U; j < count; ++j) {
                const E820Entry& reserved = entries[j];
                if (reserved.type == 1U && (reserved.attributes & 1U) != 0U)
                    continue;
                const uint64_t reserved_end = memory::clamp_physical_end(
                    reserved.base, reserved.length);
                if (candidate < reserved_end && reserved.base < candidate_end &&
                    reserved_end > skip_to) skip_to = reserved_end;
            }
            if (skip_to == 0U) return candidate;
            if (skip_to > UINT64_MAX - (memory::kPageSize - 1U)) break;
            candidate = (skip_to + memory::kPageSize - 1U) &
                        ~(memory::kPageSize - 1U);
        }
    }
    return 0U;
}

void reserve_range(uint64_t base, uint64_t length) noexcept {
    const memory::PageRange range = memory::reserved_pages(base, length);
    for (uint64_t page = range.first; page < range.end; ++page) {
        if (!used(page)) {
            set_used(page);
            --free_count;
        }
    }
}

void release_usable_range(uint64_t base, uint64_t length) noexcept {
    const memory::PageRange range = memory::fully_covered_pages(base, length);
    for (uint64_t page = range.first; page < range.end; ++page) {
        if (used(page)) {
            set_free(page);
            ++free_count;
        }
    }
}
}

void pmm_init(const BootInfoV1& info) noexcept {
    free_count = 0U;
    search_hint = kFirstAllocatablePage;
    const auto* entries = reinterpret_cast<const E820Entry*>(info.memory_map_address);
    bitmap_storage_base = find_bitmap_storage(entries, info.memory_map_count);
    if (bitmap_storage_base == 0U) {
        serial_write("SOSOS: ERROR: no contiguous usable range for PMM metadata\n");
        return;
    }
    bitmap = reinterpret_cast<uint8_t*>(bitmap_storage_base);
    allocation_bitmap = bitmap + kBitmapBytes;
    for (uint64_t i = 0U; i < kBitmapBytes; ++i) {
        bitmap[i] = 0xFFU;
        allocation_bitmap[i] = 0U;
    }

    memory::apply_e820_policy(entries, info.memory_map_count,
        [](uint64_t base, uint64_t length) noexcept {
            release_usable_range(base, length);
        },
        [](uint64_t base, uint64_t length) noexcept {
            reserve_range(base, length);
        });

    // Keep all bootstrap-owned physical memory and PMM metadata unavailable.
    reserve_range(0U, 0x100000U);
    reserve_range(info.kernel_physical_base, info.kernel_size);
    reserve_range(info.memory_map_address,
                  static_cast<uint64_t>(info.memory_map_count) * sizeof(E820Entry));
    reserve_range(0x8000U, 0x88000U);
    reserve_range(0x90000U, 0x2000U);
    reserve_range(0x200000U, 0x200000U);
    // These virtual windows are repurposed for private user mappings and
    // guarded kernel stacks; their identity-mapped physical aliases stay free
    // of PMM allocations in every address space.
    reserve_range(64ULL * 1024ULL * 1024ULL * 1024ULL,
                  1ULL * 1024ULL * 1024ULL * 1024ULL);
    reserve_range(511ULL * 1024ULL * 1024ULL * 1024ULL,
                  1ULL * 1024ULL * 1024ULL * 1024ULL);
    reserve_range(bitmap_storage_base, kBitmapBytes * 2U);

    // Select the largest power-of-two arena the firmware map can provide.
    // Buddy state is one byte per arena page, so its backing allocation grows
    // with the selected arena instead of imposing a one-page metadata ceiling.
    for (uint8_t order = kBuddyMaximumOrder; order >= kBuddyMinimumOrder; --order) {
        const uint64_t arena_pages = 1ULL << order;
        const uint64_t state_pages =
            (arena_pages + memory::kPageSize - 1U) / memory::kPageSize;
        const uint64_t state_base = pmm_alloc_contiguous_pages(
            state_pages, 1U, kBuddyPhysicalLimit);
        if (state_base == 0U) continue;
        const uint64_t arena = pmm_alloc_contiguous_pages(
            arena_pages, arena_pages, kBuddyPhysicalLimit);
        if (arena == 0U) {
            (void)pmm_free_contiguous_pages(state_base, state_pages);
            continue;
        }

        const uint32_t first = static_cast<uint32_t>(arena / memory::kPageSize);
        const bool initialized = buddy.initialize(
            reinterpret_cast<uint8_t*>(state_base),
            reinterpret_cast<uint8_t*>(arena), first,
            static_cast<uint32_t>(arena_pages), order);
        if (initialized && buddy.add_free_range(first,
                static_cast<uint32_t>(arena_pages)) &&
            kernel_heap.initialize(&buddy)) {
            buddy_arena_base = arena;
            buddy_arena_pages = static_cast<uint32_t>(arena_pages);
            buddy_ready = true;
            for (uint64_t i = 0U; i < arena_pages; ++i)
                clear_allocated(static_cast<uint64_t>(first) + i);
            free_count += arena_pages;
            break;
        }

        (void)pmm_free_contiguous_pages(arena, arena_pages);
        (void)pmm_free_contiguous_pages(state_base, state_pages);
    }
}

uint64_t pmm_alloc_page_below(uint64_t physical_limit) noexcept {
    InterruptGuard guard;
    if (bitmap == nullptr || allocation_bitmap == nullptr || free_count == 0U) return 0U;
    uint64_t end_page = physical_limit / memory::kPageSize;
    if (end_page > kPageCount) end_page = kPageCount;
    if (end_page <= kFirstAllocatablePage) return 0U;

    if (buddy_ready) {
        const uint32_t arena_first = static_cast<uint32_t>(buddy_arena_base / memory::kPageSize);
        const uint32_t arena_limit = end_page < buddy.end_page()
            ? static_cast<uint32_t>(end_page) : buddy.end_page();
        if (arena_limit > arena_first) {
            const uint32_t page = buddy.allocate_below(0U, arena_limit);
            if (page != memory::BuddyAllocator::kInvalidPage) {
                set_allocated(page);
                --free_count;
                return static_cast<uint64_t>(page) * memory::kPageSize;
            }
        }
    }

    uint64_t start_page = search_hint;
    if (start_page < kFirstAllocatablePage || start_page >= end_page) {
        start_page = kFirstAllocatablePage;
    }

    uint64_t page = memory::find_free_page(bitmap, start_page, end_page);
    if (page == UINT64_MAX && start_page > kFirstAllocatablePage) {
        page = memory::find_free_page(bitmap, kFirstAllocatablePage, start_page);
    }
    if (page == UINT64_MAX) return 0U;

    set_used(page);
    set_allocated(page);
    --free_count;
    search_hint = page + 1U;
    if (search_hint >= kPageCount) search_hint = kFirstAllocatablePage;
    return page * memory::kPageSize;
}

uint64_t pmm_alloc_contiguous_pages(uint64_t count,uint64_t alignment_pages,uint64_t physical_limit) noexcept {
 if(bitmap==nullptr||allocation_bitmap==nullptr||count==0U||alignment_pages==0U||count>kPageCount)return 0U;
 uint64_t flags;__asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
 uint64_t end=physical_limit/memory::kPageSize;if(end>kPageCount)end=kPageCount;
 uint64_t start=search_hint;if(start<kFirstAllocatablePage||start>=end)start=kFirstAllocatablePage;
 uint64_t first=UINT64_MAX;
 if(end>kFirstAllocatablePage&&count<=end-kFirstAllocatablePage){
  first=memory::find_free_run(bitmap,start,end,count,alignment_pages);
  if(first==UINT64_MAX&&start>kFirstAllocatablePage)first=memory::find_free_run(bitmap,kFirstAllocatablePage,start,count,alignment_pages);
 }
 if(first!=UINT64_MAX){for(uint64_t i=0U;i<count;++i){set_used(first+i);set_allocated(first+i);}
  free_count-=count;search_hint=first+count;if(search_hint>=kPageCount)search_hint=kFirstAllocatablePage;}
 if((flags&(1ULL<<9U))!=0U)__asm__ volatile("sti":::"memory");
 return first==UINT64_MAX?0U:first*memory::kPageSize;
}
bool pmm_free_contiguous_pages(uint64_t base,uint64_t count) noexcept {
 if(bitmap==nullptr||allocation_bitmap==nullptr||count==0U||(base&(memory::kPageSize-1U))!=0U||base<0x100000U||base>=kMaxPhysical)return false;
 uint64_t flags;__asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
 const uint64_t first=base/memory::kPageSize;bool valid=count<=kPageCount-first;
 if(valid&&buddy_ready){
  const uint64_t arena_first=buddy_arena_base/memory::kPageSize;
  const uint64_t arena_end=arena_first+buddy_arena_pages;
  if(first<arena_end&&first+count>arena_first)valid=false;
 }
 for(uint64_t i=0U;valid&&i<count;++i)valid=used(first+i)&&allocated(first+i);
 if(valid){for(uint64_t i=0U;i<count;++i){clear_allocated(first+i);set_free(first+i);}
  free_count+=count;if(first<search_hint)search_hint=first;}
 if((flags&(1ULL<<9U))!=0U)__asm__ volatile("sti":::"memory");
 return valid;
}

uint64_t pmm_alloc_page() noexcept {
    return pmm_alloc_page_below(kMaxPhysical);
}

bool pmm_page_is_allocated(uint64_t address) noexcept {
    InterruptGuard guard;
    if (bitmap == nullptr || allocation_bitmap == nullptr ||
        (address & (memory::kPageSize - 1U)) != 0U ||
        address < 0x100000U || address >= kMaxPhysical) return false;
    const uint64_t page = address / memory::kPageSize;
    return used(page) && allocated(page);
}

bool pmm_free_page(uint64_t address) noexcept {
    InterruptGuard guard;
    if (bitmap == nullptr || allocation_bitmap == nullptr ||
        (address & (memory::kPageSize - 1U)) != 0U ||
        address < 0x100000U || address >= kMaxPhysical) {
        return false;
    }
    const uint64_t page = address / memory::kPageSize;
    if (!used(page) || !allocated(page)) return false;
    if (buddy_ready) {
        const uint64_t arena_first = buddy_arena_base / memory::kPageSize;
        const uint64_t arena_end = arena_first + buddy_arena_pages;
        if (page >= arena_first && page < arena_end) {
            if (!buddy.release(static_cast<uint32_t>(page), 0U)) return false;
            clear_allocated(page);
            ++free_count;
            return true;
        }
    }
    clear_allocated(page);
    set_free(page);
    ++free_count;
    if (page < search_hint) search_hint = page;
    return true;
}

void* pmm_heap_allocate(uint64_t bytes) noexcept {
    InterruptGuard guard;
    if (!buddy_ready || bitmap == nullptr) return nullptr;
    const uint32_t before = buddy.free_pages();
    void* result = kernel_heap.allocate(bytes);
    const uint32_t after = buddy.free_pages();
    free_count -= static_cast<uint64_t>(before - after);
    return result;
}
bool pmm_heap_release(void* pointer) noexcept {
    InterruptGuard guard;
    if (!buddy_ready || bitmap == nullptr) return false;
    const uint32_t before = buddy.free_pages();
    const bool result = kernel_heap.release(pointer);
    const uint32_t after = buddy.free_pages();
    free_count += static_cast<uint64_t>(after - before);
    return result;
}
bool pmm_buddy_ready() noexcept { return buddy_ready; }
uint64_t pmm_free_pages() noexcept {
    return bitmap == nullptr ? 0U : __atomic_load_n(&free_count, __ATOMIC_RELAXED);
}
}

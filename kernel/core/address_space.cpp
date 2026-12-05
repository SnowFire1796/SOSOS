#include "sosos/address_space.hpp"
#include "sosos/process.hpp"
#include "sosos/kernel.hpp"
#include "sosos/user_abi.hpp"
#include "sosos/vmm_paging.hpp"
#include "sosos/resource_ownership.hpp"
#include "sosos/shared_memory_policy.hpp"

namespace sosos {
namespace {
struct InterruptGuard {
    bool restore;
    InterruptGuard() noexcept {
        uint64_t flags;
        __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags) : : "memory");
        restore = (flags & (1ULL << 9U)) != 0U;
    }
    ~InterruptGuard() noexcept {
        if (restore) __asm__ volatile("sti" : : : "memory");
    }
};
constexpr uint64_t kDirectMapLimit = 512ULL * 1024ULL * 1024ULL * 1024ULL;
constexpr uint16_t kUserPdptIndex = 64U;
constexpr uint32_t kNoActiveSpace = UINT32_MAX;
constexpr uint64_t kPresent = vmm::kPresent;
constexpr uint64_t kWritable = vmm::kWritable;
constexpr uint64_t kUser = vmm::kUser;
constexpr uint64_t kNoExecute = vmm::kNoExecute;
struct MappingRecord { uint64_t virtual_address; uint64_t physical_address; uint64_t shared_handle; };
constexpr uint32_t kSharedSlots = 16U;
constexpr uint32_t kSharedMaxPages = 16384U;
constexpr uint32_t kSharedTotalPageQuota = 32768U;
struct SharedSlot {
    bool used;
    uint32_t generation;
    uint32_t owner_pid;
    uint32_t page_count;
    uint32_t grant_count;
    uint32_t grant_pids[8U];
    uint32_t pin_total;
    uint32_t pin_pids[8U];
    uint32_t pin_counts[8U];
    uint64_t* frames;
};
SharedSlot shared_slots[kSharedSlots]{};
uint64_t encode_shared(uint32_t index, uint32_t generation) noexcept {
    return (static_cast<uint64_t>(generation) << 32U) | (static_cast<uint64_t>(index) + 1U);
}
bool decode_shared(uint64_t handle, uint32_t* index, SharedSlot** slot) noexcept {
    const uint32_t encoded = static_cast<uint32_t>(handle);
    const uint32_t generation = static_cast<uint32_t>(handle >> 32U);
    if (handle == 0U || encoded == 0U || encoded > kSharedSlots || generation == 0U ||
        index == nullptr || slot == nullptr) return false;
    const uint32_t i = encoded - 1U;
    if (!shared_slots[i].used || shared_slots[i].generation != generation) return false;
    *index = i; *slot = &shared_slots[i]; return true;
}
struct SpaceSlot {
    bool used;
    bool destroying;
    bool process_owned;
    uint32_t generation;
    uint64_t root;
    uint64_t pdpt;
    uint32_t mapping_count;
    uint32_t mapping_capacity;
    MappingRecord* mappings;
};
SpaceSlot* spaces = nullptr;
uint32_t space_capacity = 0U;
uint64_t kernel_root = 0U;
uint64_t kernel_pdpt_entries[512]{};
uint32_t active_slot = kNoActiveSpace;

bool ensure_space_capacity(uint32_t required) noexcept {
    if (required <= space_capacity) return true;
    uint32_t next_capacity = space_capacity == 0U ? 8U : space_capacity;
    while (next_capacity < required) {
        if (next_capacity > UINT32_MAX / 2U) { next_capacity = required; break; }
        next_capacity *= 2U;
    }
    if (next_capacity > UINT32_MAX / sizeof(SpaceSlot)) return false;
    auto* next = static_cast<SpaceSlot*>(
        pmm_heap_allocate(static_cast<uint64_t>(next_capacity) * sizeof(SpaceSlot)));
    if (next == nullptr) return false;
    for (uint32_t i = 0U; i < next_capacity; ++i)
        next[i] = i < space_capacity ? spaces[i] : SpaceSlot{};
    if (spaces != nullptr && !pmm_heap_release(spaces)) {
        (void)pmm_heap_release(next); return false;
    }
    spaces = next; space_capacity = next_capacity; return true;
}
bool ensure_mapping_capacity(SpaceSlot& slot, uint32_t required) noexcept {
    if (required <= slot.mapping_capacity) return true;
    uint32_t next_capacity = slot.mapping_capacity == 0U ? 16U : slot.mapping_capacity;
    while (next_capacity < required) {
        if (next_capacity > UINT32_MAX / 2U) { next_capacity = required; break; }
        next_capacity *= 2U;
    }
    if (next_capacity > UINT32_MAX / sizeof(MappingRecord)) return false;
    auto* next = static_cast<MappingRecord*>(
        pmm_heap_allocate(static_cast<uint64_t>(next_capacity) * sizeof(MappingRecord)));
    if (next == nullptr) return false;
    for (uint32_t i = 0U; i < slot.mapping_count; ++i) next[i] = slot.mappings[i];
    if (slot.mappings != nullptr && !pmm_heap_release(slot.mappings)) {
        (void)pmm_heap_release(next); return false;
    }
    slot.mappings = next; slot.mapping_capacity = next_capacity; return true;
}

uint64_t read_cr3() noexcept {
    uint64_t value;
    __asm__ volatile("mov %%cr3, %0" : "=r"(value));
    return value & vmm::kPhysicalAddressMask;
}
void write_cr3(uint64_t value) noexcept {
    __asm__ volatile("mov %0, %%cr3" : : "r"(value) : "memory");
}
bool interrupts_disable() noexcept {
    uint64_t flags;
    __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags) : : "memory");
    return (flags & (1ULL << 9U)) != 0U;
}
void interrupts_restore(bool enabled) noexcept {
    if (enabled) __asm__ volatile("sti" : : : "memory");
}
uint64_t* table(uint64_t physical) noexcept {
    if (physical == 0U || physical >= kDirectMapLimit ||
        (physical & (vmm::kPageSize - 1U)) != 0U) return nullptr;
    return reinterpret_cast<uint64_t*>(physical);
}
uint64_t allocate_table() noexcept {
    const uint64_t physical = pmm_alloc_page_below(kDirectMapLimit);
    uint64_t* entries = table(physical);
    if (entries == nullptr) {
        if (physical != 0U) (void)pmm_free_page(physical);
        return 0U;
    }
    for (uint32_t i = 0U; i < 512U; ++i) entries[i] = 0U;
    return physical;
}
bool decode(AddressSpaceHandle handle, uint32_t* index, SpaceSlot** slot,
            bool allow_destroying = false) noexcept {
    const uint32_t encoded = static_cast<uint32_t>(handle);
    const uint32_t generation = static_cast<uint32_t>(handle >> 32U);
    if (handle == 0U || encoded == 0U || encoded > space_capacity || generation == 0U ||
        index == nullptr || slot == nullptr || spaces == nullptr) return false;
    const uint32_t i = encoded - 1U;
    if (!spaces[i].used || spaces[i].generation != generation ||
        (spaces[i].destroying && !allow_destroying)) return false;
    *index = i; *slot = &spaces[i]; return true;
}
AddressSpaceHandle encode(uint32_t index, uint32_t generation) noexcept {
    return (static_cast<uint64_t>(generation) << 32U) |
           (static_cast<uint64_t>(index) + 1ULL);
}
void retry_pending_destroys() noexcept {
    if (spaces == nullptr) return;
    for (uint32_t i = 0U; i < space_capacity; ++i) {
        if (!spaces[i].used || !spaces[i].destroying || spaces[i].process_owned) continue;
        (void)address_space_destroy(encode(i, spaces[i].generation));
    }
}
bool valid_user_page(uint64_t address, uint64_t permissions) noexcept {
    return user_abi::is_user_address(address) &&
           address < vmm::kLowCanonicalLimit &&
           (address & (vmm::kPageSize - 1U)) == 0U &&
           (permissions & kUser) != 0U && vmm::valid_permissions(permissions) &&
           ((permissions & kWritable) == 0U || (permissions & kNoExecute) != 0U) &&
           vmm::pdpt_index(address) == kUserPdptIndex;
}
bool walk_leaf(SpaceSlot& space, uint64_t address, bool create,
               uint64_t** leaf) noexcept {
    if (leaf == nullptr || !vmm::valid_virtual_address(address) ||
        vmm::pml4_index(address) != 0U || vmm::pdpt_index(address) != kUserPdptIndex) return false;
    uint64_t* pdpt = table(space.pdpt);
    if (pdpt == nullptr) return false;
    const uint16_t pi = vmm::pdpt_index(address);
    uint64_t pe = pdpt[pi];
    if ((pe & kPresent) == 0U) {
        if (!create) return false;
        const uint64_t frame = allocate_table();
        if (frame == 0U) return false;
        pe = frame | kPresent | kWritable | kUser;
        pdpt[pi] = pe;
    }
    uint64_t* pd = table(pe & vmm::kPhysicalAddressMask);
    if (pd == nullptr) return false;
    const uint16_t di = vmm::pd_index(address);
    uint64_t de = pd[di];
    if ((de & kPresent) == 0U) {
        if (!create) return false;
        const uint64_t frame = allocate_table();
        if (frame == 0U) return false;
        de = frame | kPresent | kWritable | kUser;
        pd[di] = de;
    } else if ((de & vmm::kLargePage) != 0U) {
        return false;
    }
    uint64_t* pt = table(de & vmm::kPhysicalAddressMask);
    if (pt == nullptr) return false;
    *leaf = &pt[vmm::pt_index(address)];
    return true;
}
bool translate(SpaceSlot& space, uint64_t address, uint64_t* physical,
               uint64_t* permissions) noexcept {
    if (physical == nullptr || space.mapping_count > space.mapping_capacity ||
        (space.mapping_count != 0U && space.mappings == nullptr) ||
        !user_abi::is_user_address(address) ||
        address >= vmm::kLowCanonicalLimit || vmm::pdpt_index(address) != kUserPdptIndex) return false;
    uint64_t* pdpt = table(space.pdpt);
    if (pdpt == nullptr) return false;
    const uint64_t pe = pdpt[vmm::pdpt_index(address)];
    if ((pe & (kPresent | kUser)) != (kPresent | kUser)) return false;
    uint64_t* pd = table(pe & vmm::kPhysicalAddressMask);
    if (pd == nullptr) return false;
    const uint64_t de = pd[vmm::pd_index(address)];
    if ((de & (kPresent | kUser)) != (kPresent | kUser) ||
        (de & vmm::kLargePage) != 0U) return false;
    uint64_t* pt = table(de & vmm::kPhysicalAddressMask);
    if (pt == nullptr) return false;
    const uint64_t entry = pt[vmm::pt_index(address)];
    if ((entry & (kPresent | kUser)) != (kPresent | kUser)) return false;
    const uint64_t frame = entry & vmm::kPhysicalAddressMask;
    const uint64_t page_address = address & ~(vmm::kPageSize - 1U);
    uint32_t ownership_matches = 0U;
    for (uint32_t i = 0U; i < space.mapping_count; ++i) {
        if (space.mappings[i].virtual_address == page_address &&
            space.mappings[i].physical_address == frame) ++ownership_matches;
    }
    if (ownership_matches != 1U || !pmm_page_is_allocated(frame)) return false;
    *physical = frame | (address & (vmm::kPageSize - 1U));
    if (permissions != nullptr) *permissions = entry & vmm::kPermissionMask;
    return true;
}
bool copy_user(SpaceSlot& space, uint64_t user_address, void* kernel_buffer,
               uint64_t length, bool to_user) noexcept {
    if (!user_abi::is_user_range(user_address, length) ||
        (length != 0U && kernel_buffer == nullptr)) return false;
    auto* bytes = static_cast<uint8_t*>(kernel_buffer);
    uint64_t copied = 0U;
    while (copied < length) {
        const uint64_t current = user_address + copied;
        uint64_t physical = 0U, permissions = 0U;
        if (!translate(space, current, &physical, &permissions) ||
            (to_user && (permissions & kWritable) == 0U)) return false;
        const uint64_t offset = current & (vmm::kPageSize - 1U);
        uint64_t chunk = vmm::kPageSize - offset;
        if (chunk > length - copied) chunk = length - copied;
        auto* memory = reinterpret_cast<volatile uint8_t*>(physical);
        for (uint64_t i = 0U; i < chunk; ++i) {
            if (to_user) memory[i] = bytes[copied + i];
            else bytes[copied + i] = memory[i];
        }
        copied += chunk;
    }
    return true;
}
bool validate_space_ownership(SpaceSlot& space) noexcept {
    if (space.mapping_count > space.mapping_capacity ||
        (space.mapping_count != 0U && space.mappings == nullptr) ||
        space.root == space.pdpt || !pmm_page_is_allocated(space.root) ||
        !pmm_page_is_allocated(space.pdpt)) return false;
    uint64_t* root = table(space.root);
    uint64_t* pdpt = table(space.pdpt);
    if (root == nullptr || pdpt == nullptr ||
        (root[0] & (kPresent | kWritable | kUser)) !=
            (kPresent | kWritable | kUser) ||
        (root[0] & vmm::kPhysicalAddressMask) != space.pdpt) return false;
    for (uint32_t i = 1U; i < 512U; ++i)
        if (root[i] != 0U) return false;

    const uint64_t pdpt_entry = pdpt[kUserPdptIndex];
    if ((pdpt_entry & kPresent) == 0U)
        return pdpt_entry == 0U && space.mapping_count == 0U;
    if ((pdpt_entry & (kUser | kWritable)) != (kUser | kWritable) ||
        (pdpt_entry & vmm::kLargePage) != 0U) return false;
    const uint64_t pd_physical = pdpt_entry & vmm::kPhysicalAddressMask;
    if (pd_physical == space.root || pd_physical == space.pdpt ||
        !pmm_page_is_allocated(pd_physical)) return false;
    uint64_t* pd = table(pd_physical);
    if (pd == nullptr) return false;

    uint32_t leaf_count = 0U;
    for (uint32_t di = 0U; di < 512U; ++di) {
        const uint64_t pd_entry = pd[di];
        if ((pd_entry & kPresent) == 0U) {
            if (pd_entry != 0U) return false;
            continue;
        }
        if ((pd_entry & (kUser | kWritable)) != (kUser | kWritable) ||
            (pd_entry & vmm::kLargePage) != 0U) return false;
        const uint64_t pt_physical = pd_entry & vmm::kPhysicalAddressMask;
        if (pt_physical == space.root || pt_physical == space.pdpt ||
            pt_physical == pd_physical || !pmm_page_is_allocated(pt_physical))
            return false;
        for (uint32_t previous = 0U; previous < di; ++previous) {
            const uint64_t previous_entry = pd[previous];
            if ((previous_entry & kPresent) != 0U &&
                (previous_entry & vmm::kPhysicalAddressMask) == pt_physical)
                return false;
        }
        uint64_t* pt = table(pt_physical);
        if (pt == nullptr) return false;

        for (uint32_t ti = 0U; ti < 512U; ++ti) {
            const uint64_t entry = pt[ti];
            if ((entry & kPresent) == 0U) {
                if (entry != 0U) return false;
                continue;
            }
            const uint64_t virtual_address = user_abi::kUserAddressMin |
                (static_cast<uint64_t>(di) << 21U) |
                (static_cast<uint64_t>(ti) << 12U);
            const uint64_t permissions = entry & (kUser | kWritable | kNoExecute);
            if (!valid_user_page(virtual_address, permissions)) return false;
            const uint64_t physical = entry & vmm::kPhysicalAddressMask;
            if (physical == space.root || physical == space.pdpt ||
                physical == pd_physical || physical == pt_physical ||
                !pmm_page_is_allocated(physical)) return false;
            for (uint32_t table_index = 0U; table_index < 512U; ++table_index) {
                const uint64_t candidate = pd[table_index];
                if ((candidate & kPresent) != 0U &&
                    (candidate & vmm::kPhysicalAddressMask) == physical)
                    return false;
            }

            uint32_t record = UINT32_MAX;
            for (uint32_t i = 0U; i < space.mapping_count; ++i) {
                if (space.mappings[i].virtual_address == virtual_address &&
                    space.mappings[i].physical_address == physical) {
                    if (record != UINT32_MAX) return false;
                    record = i;
                }
                if (space.mappings[i].physical_address == physical &&
                    space.mappings[i].virtual_address != virtual_address) return false;
            }
            if (record == UINT32_MAX) return false;
            if (space.mappings[record].shared_handle != 0U) {
                uint32_t shared_index = 0U;
                SharedSlot* shared = nullptr;
                if (!decode_shared(space.mappings[record].shared_handle,
                                   &shared_index, &shared)) return false;
                bool frame_owned = false;
                for (uint32_t page = 0U; page < shared->page_count; ++page)
                    if (shared->frames[page] == physical) { frame_owned = true; break; }
                if (!frame_owned) return false;
            }
            ++leaf_count;
        }
    }
    return leaf_count == space.mapping_count;
}

bool free_space_tables(SpaceSlot& space) noexcept {
    if (space.pdpt == 0U) return true;
    uint64_t* pdpt = table(space.pdpt);
    if (pdpt == nullptr) return false;

    const uint64_t pdpt_entry = pdpt[kUserPdptIndex];
    if ((pdpt_entry & kPresent) != 0U) {
        if ((pdpt_entry & vmm::kLargePage) != 0U) return false;
        const uint64_t pd_physical = pdpt_entry & vmm::kPhysicalAddressMask;
        uint64_t* pd = table(pd_physical);
        if (pd == nullptr) return false;

        for (uint32_t di = 0U; di < 512U; ++di) {
            const uint64_t pd_entry = pd[di];
            if ((pd_entry & kPresent) == 0U) {
                if (pd_entry != 0U) return false;
                continue;
            }
            if ((pd_entry & vmm::kLargePage) != 0U) return false;
            const uint64_t pt_physical = pd_entry & vmm::kPhysicalAddressMask;
            uint64_t* pt = table(pt_physical);
            if (pt == nullptr) return false;
            for (uint32_t ti = 0U; ti < 512U; ++ti)
                if (pt[ti] != 0U) return false;

            // Detach first. If PMM refuses the release, restore the parent
            // entry so the still-owned table remains reachable for retry.
            pd[di] = 0U;
            uint64_t pt_owner = pt_physical;
            if (!resource_detail::release_owned(pt_owner,
                    [](uint64_t frame) noexcept { return pmm_free_page(frame); })) {
                pd[di] = pd_entry;
                return false;
            }
        }

        pdpt[kUserPdptIndex] = 0U;
        uint64_t pd_owner = pd_physical;
        if (!resource_detail::release_owned(pd_owner,
                [](uint64_t frame) noexcept { return pmm_free_page(frame); })) {
            pdpt[kUserPdptIndex] = pdpt_entry;
            return false;
        }
    } else if (pdpt_entry != 0U) {
        return false;
    }

    // The PDPT also contains shared kernel mappings, but those child tables
    // are not owned by this address space. Only the PDPT page itself is freed.
    uint64_t* root = table(space.root);
    if (root == nullptr) return false;
    const uint64_t root_entry = root[0];
    if ((root_entry & vmm::kPhysicalAddressMask) != space.pdpt ||
        (root_entry & kPresent) == 0U) return false;
    root[0] = 0U;
    if (!resource_detail::release_owned(space.pdpt,
            [](uint64_t frame) noexcept { return pmm_free_page(frame); })) {
        root[0] = root_entry;
        return false;
    }
    return true;
}
}

bool address_space_init() noexcept {
    InterruptGuard guard;
    if (kernel_root != 0U) return read_cr3() == kernel_root;
    kernel_root = read_cr3();
    uint64_t* root = table(kernel_root);
    if (root == nullptr || (root[0] & kPresent) == 0U) {
        kernel_root = 0U; return false;
    }
    uint64_t* pdpt = table(root[0] & vmm::kPhysicalAddressMask);
    if (pdpt == nullptr || (pdpt[0] & kPresent) == 0U) {
        kernel_root = 0U; return false;
    }
    for(uint32_t i=0U;i<512U;++i)kernel_pdpt_entries[i]=i==kUserPdptIndex?0U:(pdpt[i]&~kUser);
    if(!ensure_space_capacity(8U)){kernel_root=0U;return false;}
    return true;
}

AddressSpaceHandle address_space_create() noexcept {
    InterruptGuard guard;
    if (kernel_root == 0U && !address_space_init()) return 0U;
    // A previous caller may have lost its external handle after a failed
    // rollback. Retry internally retained teardown records before allocating.
    retry_pending_destroys();
    const bool enabled = interrupts_disable();
    if (!ensure_space_capacity(space_capacity == 0U ? 8U : space_capacity)) {
        interrupts_restore(enabled); return 0U;
    }
    uint32_t index = 0U;
    while (index < space_capacity && spaces[index].used) ++index;
    if (index == space_capacity) {
        if (space_capacity == UINT32_MAX || !ensure_space_capacity(space_capacity + 1U)) {
            interrupts_restore(enabled); return 0U;
        }
    }
    SpaceSlot& slot = spaces[index];
    if (slot.generation == 0U) slot.generation = 1U;
    const uint64_t root_frame = allocate_table();
    const uint64_t pdpt_frame = allocate_table();
    if (root_frame == 0U || pdpt_frame == 0U) {
        if (root_frame != 0U) (void)pmm_free_page(root_frame);
        if (pdpt_frame != 0U) (void)pmm_free_page(pdpt_frame);
        interrupts_restore(enabled); return 0U;
    }
    auto* root = table(root_frame);
    auto* pdpt = table(pdpt_frame);
    root[0] = pdpt_frame | kPresent | kWritable | kUser;
    for(uint32_t i=0U;i<512U;++i)pdpt[i]=kernel_pdpt_entries[i];
    pdpt[kUserPdptIndex]=0U;
    slot.root = root_frame; slot.pdpt = pdpt_frame;
    slot.mapping_count = 0U; slot.used = true;
    slot.destroying = false; slot.process_owned = false;
    const AddressSpaceHandle handle = encode(index, slot.generation);
    interrupts_restore(enabled);
    return handle;
}

bool address_space_mark_process_owned(AddressSpaceHandle handle) noexcept {
    InterruptGuard guard;
    uint32_t index = 0U;
    SpaceSlot* slot = nullptr;
    if (!decode(handle, &index, &slot) || slot->destroying) return false;
    slot->process_owned = true;
    return true;
}

bool address_space_destroy(AddressSpaceHandle handle) noexcept {
    InterruptGuard guard;
    uint32_t index = 0U;
    SpaceSlot* slot = nullptr;
    if (!decode(handle, &index, &slot, true)) return false;
    if (!slot->destroying && !validate_space_ownership(*slot)) return false;
    if (active_slot == index && !address_space_activate_kernel()) return false;

    const bool enabled = interrupts_disable();
    slot->destroying = true;

    // Commit each successful unmap to the ownership ledger immediately.
    // This makes a partially completed teardown safe to retry: no retry can
    // encounter a PTE that was already cleared by an earlier attempt.
    for (uint32_t i = 0U; i < slot->mapping_count;) {
        MappingRecord mapping = slot->mappings[i];
        if (mapping.physical_address == 0U) {
            interrupts_restore(enabled);
            return false;
        }
        uint64_t* leaf = nullptr;
        if (!walk_leaf(*slot, mapping.virtual_address, false, &leaf) ||
            leaf == nullptr || (*leaf & kPresent) == 0U ||
            (*leaf & vmm::kPhysicalAddressMask) != mapping.physical_address) {
            interrupts_restore(enabled);
            return false;
        }
        const uint64_t old_entry = *leaf;
        *leaf = 0U;
        if (mapping.shared_handle == 0U &&
            !resource_detail::release_owned(mapping.physical_address,
                [](uint64_t frame) noexcept { return pmm_free_page(frame); })) {
            *leaf = old_entry;
            interrupts_restore(enabled);
            return false;
        }

        for (uint32_t next = i + 1U; next < slot->mapping_count; ++next)
            slot->mappings[next - 1U] = slot->mappings[next];
        --slot->mapping_count;
    }

    if (!free_space_tables(*slot)) {
        interrupts_restore(enabled);
        return false;
    }

    if (slot->root != 0U) {
        uint64_t* root = table(slot->root);
        if (root == nullptr) {
            interrupts_restore(enabled);
            return false;
        }
        const uint64_t old_entry = root[0];
        root[0] = 0U;
        if (!resource_detail::release_owned(slot->root,
                [](uint64_t frame) noexcept { return pmm_free_page(frame); })) {
            root[0] = old_entry;
            interrupts_restore(enabled);
            return false;
        }
    }

    if (slot->mappings != nullptr) {
        if (!pmm_heap_release(slot->mappings)) {
            interrupts_restore(enabled);
            return false;
        }
        slot->mappings = nullptr;
    }
    slot->mapping_capacity = 0U;
    slot->mapping_count = 0U;
    slot->used = false;
    slot->destroying = false;
    slot->process_owned = false;
    ++slot->generation;
    if (slot->generation == 0U) slot->generation = 1U;
    interrupts_restore(enabled);
    return true;
}

bool address_space_activate(AddressSpaceHandle handle) noexcept {
    InterruptGuard guard;
    uint32_t index = 0U; SpaceSlot* slot = nullptr;
    if (!decode(handle, &index, &slot)) return false;
    write_cr3(slot->root);
    active_slot = index;
    return true;
}
bool address_space_activate_kernel() noexcept {
    InterruptGuard guard;
    if (kernel_root == 0U) return false;
    write_cr3(kernel_root); active_slot = kNoActiveSpace; return true;
}
uint64_t address_space_kernel_root() noexcept { return kernel_root; }
bool address_space_sync_kernel_mappings(AddressSpaceHandle handle) noexcept {
    InterruptGuard guard;
 uint32_t index=0U;SpaceSlot* slot=nullptr;
 if(!decode(handle,&index,&slot)||kernel_root==0U)return false;
 uint64_t* root=table(kernel_root);if(root==nullptr)return false;
 uint64_t* kernel_pdpt=table(root[0]&vmm::kPhysicalAddressMask);
 uint64_t* target=table(slot->pdpt);if(kernel_pdpt==nullptr||target==nullptr)return false;
 for(uint32_t i=0U;i<512U;++i)if(i!=kUserPdptIndex)target[i]=kernel_pdpt[i]&~kUser;
 if(active_slot==index)write_cr3(slot->root);
 return true;
}

bool address_space_allocate_page(AddressSpaceHandle handle, uint64_t virtual_address,
                                 uint64_t permissions, uint64_t* physical_out) noexcept {
    InterruptGuard guard;
    uint32_t index = 0U; SpaceSlot* slot = nullptr;
    if (!decode(handle, &index, &slot) || !validate_space_ownership(*slot) ||
        !valid_user_page(virtual_address, permissions) ||
        slot->mapping_count == UINT32_MAX ||
        !ensure_mapping_capacity(*slot, slot->mapping_count + 1U)) return false;
    const bool enabled = interrupts_disable();
    uint64_t* leaf = nullptr;
    bool ok = walk_leaf(*slot, virtual_address, true, &leaf) && (*leaf & kPresent) == 0U;
    uint64_t frame = 0U;
    if (ok) {
        frame = pmm_alloc_page_below(kDirectMapLimit);
        ok = frame != 0U;
    }
    if (ok) {
        auto* memory = reinterpret_cast<volatile uint64_t*>(frame);
        for (uint32_t i = 0U; i < 512U; ++i) memory[i] = 0U;
        *leaf = vmm::make_page_entry(frame, permissions);
        ok = *leaf != 0U;
    }
    if (ok) {
        slot->mappings[slot->mapping_count++] = {virtual_address, frame, 0U};
        if (physical_out != nullptr) *physical_out = frame;
    } else if (frame != 0U) {
        (void)pmm_free_page(frame);
    }
    interrupts_restore(enabled);
    return ok;
}


bool address_space_unmap_page(AddressSpaceHandle handle,uint64_t virtual_address) noexcept {
    InterruptGuard guard;
    uint32_t index=0U;SpaceSlot* slot=nullptr;
    if(!decode(handle,&index,&slot)||!validate_space_ownership(*slot)||
       !valid_user_page(virtual_address,kUser|kNoExecute))return false;
    const bool enabled=interrupts_disable();
    uint32_t record=slot->mapping_count;
    for(uint32_t i=0U;i<slot->mapping_count;++i)
        if(slot->mappings[i].virtual_address==virtual_address){record=i;break;}
    if(record==slot->mapping_count){interrupts_restore(enabled);return false;}
    uint64_t* pdpt=table(slot->pdpt);
    if(pdpt==nullptr){interrupts_restore(enabled);return false;}
    const uint64_t pe=pdpt[kUserPdptIndex];
    if((pe&kPresent)==0U){interrupts_restore(enabled);return false;}
    uint64_t* pd=table(pe&vmm::kPhysicalAddressMask);
    if(pd==nullptr){interrupts_restore(enabled);return false;}
    const uint16_t di=vmm::pd_index(virtual_address);
    const uint64_t de=pd[di];
    if((de&kPresent)==0U||(de&vmm::kLargePage)!=0U){interrupts_restore(enabled);return false;}
    uint64_t* pt=table(de&vmm::kPhysicalAddressMask);
    if(pt==nullptr){interrupts_restore(enabled);return false;}
    const uint16_t ti=vmm::pt_index(virtual_address);
    const uint64_t entry=pt[ti];
    if((entry&kPresent)==0U||
       (entry&vmm::kPhysicalAddressMask)!=slot->mappings[record].physical_address){
        interrupts_restore(enabled);return false;
    }
    const uint64_t physical=slot->mappings[record].physical_address;
    // Release must succeed before dropping the only ownership record. With
    // interrupts masked, the frame cannot be reallocated before the PTE is
    // cleared and any local translation is invalidated.
    if(slot->mappings[record].shared_handle==0U&&!pmm_free_page(physical)){
        interrupts_restore(enabled);return false;
    }
    pt[ti]=0U;
    if(active_slot==index)
        __asm__ volatile("invlpg (%0)"::"r"(virtual_address):"memory");
    for(uint32_t i=record+1U;i<slot->mapping_count;++i)
        slot->mappings[i-1U]=slot->mappings[i];
    --slot->mapping_count;
    bool pt_empty=true;
    for(uint32_t i=0U;i<512U;++i)if((pt[i]&kPresent)!=0U){pt_empty=false;break;}
    if(pt_empty && pmm_free_page(de&vmm::kPhysicalAddressMask)){
        // Keep the owning PDE intact if releasing the empty PT fails.
        pd[di]=0U;
        bool pd_empty=true;
        for(uint32_t i=0U;i<512U;++i)if((pd[i]&kPresent)!=0U){pd_empty=false;break;}
        if(pd_empty && pmm_free_page(pe&vmm::kPhysicalAddressMask)){
            // Likewise, retain the PDPT entry if the empty PD could not be freed.
            pdpt[kUserPdptIndex]=0U;
        }
    }
    interrupts_restore(enabled);
    return true;
}

bool address_space_protect_page(AddressSpaceHandle handle, uint64_t virtual_address,
                                uint64_t permissions) noexcept {
    InterruptGuard guard;
    uint32_t index = 0U; SpaceSlot* slot = nullptr;
    if (!decode(handle, &index, &slot) || !validate_space_ownership(*slot) ||
        !valid_user_page(virtual_address, permissions)) return false;
    const bool enabled=interrupts_disable();
    uint64_t* leaf = nullptr;
    if (!walk_leaf(*slot, virtual_address, false, &leaf) || (*leaf & kPresent) == 0U) { interrupts_restore(enabled); return false; }
    *leaf = (*leaf & vmm::kPhysicalAddressMask) | vmm::make_page_entry(0U, permissions);
    *leaf = (*leaf & vmm::kPhysicalAddressMask) | kPresent | permissions;
    if (active_slot == index) {
        __asm__ volatile("invlpg (%0)" : : "r"(virtual_address) : "memory");
    }
    interrupts_restore(enabled);
    return true;
}

bool address_space_translate(AddressSpaceHandle handle, uint64_t virtual_address,
                             uint64_t* physical_out, uint64_t* permissions_out) noexcept {
    InterruptGuard guard;
    uint32_t index = 0U; SpaceSlot* slot = nullptr;
    return decode(handle, &index, &slot) &&
           translate(*slot, virtual_address, physical_out, permissions_out);
}
bool address_space_copy_from_user(AddressSpaceHandle handle, void* destination,
                                  uint64_t source, uint64_t length) noexcept {
    InterruptGuard guard;
    uint32_t index = 0U; SpaceSlot* slot = nullptr;
    return decode(handle, &index, &slot) &&
           copy_user(*slot, source, destination, length, false);
}
bool address_space_copy_to_user(AddressSpaceHandle handle, uint64_t destination,
                                const void* source, uint64_t length) noexcept {
    InterruptGuard guard;
    uint32_t index = 0U; SpaceSlot* slot = nullptr;
    return decode(handle, &index, &slot) &&
           copy_user(*slot, destination, const_cast<void*>(source), length, true);
}

uint64_t address_space_shared_create(uint32_t owner_pid,uint32_t page_count) noexcept {
    InterruptGuard guard;
    if (owner_pid == 0U || page_count == 0U || page_count > kSharedMaxPages) return 0U;
    uint64_t allocated_pages=0U;
    for(uint32_t i=0U;i<kSharedSlots;++i)if(shared_slots[i].used)allocated_pages+=shared_slots[i].page_count;
    if(allocated_pages+page_count>kSharedTotalPageQuota)return 0U;
    uint32_t index = 0U;
    while (index < kSharedSlots && shared_slots[index].used) ++index;
    if (index == kSharedSlots) return 0U;
    SharedSlot& slot = shared_slots[index];
    if (slot.generation == 0U) slot.generation = 1U;
    auto* frames = static_cast<uint64_t*>(
        pmm_heap_allocate(static_cast<uint64_t>(page_count) * sizeof(uint64_t)));
    if (frames == nullptr) return 0U;
    for (uint32_t i = 0U; i < page_count; ++i) frames[i] = 0U;
    uint32_t allocated = 0U;
    for (; allocated < page_count; ++allocated) {
        const uint64_t frame = pmm_alloc_page_below(kDirectMapLimit);
        if (frame == 0U) break;
        frames[allocated] = frame;
        auto* bytes = reinterpret_cast<volatile uint64_t*>(frame);
        for (uint32_t word = 0U; word < 512U; ++word) bytes[word] = 0U;
    }
    if (allocated != page_count) {
        for (uint32_t i = 0U; i < allocated; ++i) (void)pmm_free_page(frames[i]);
        (void)pmm_heap_release(frames);
        return 0U;
    }
    slot.used = true;
    slot.owner_pid = owner_pid;
    slot.page_count = page_count;
    slot.grant_count = 0U;
    slot.pin_total=0U;
    for(uint32_t grant=0U;grant<8U;++grant){slot.grant_pids[grant]=0U;slot.pin_pids[grant]=0U;slot.pin_counts[grant]=0U;}
    slot.frames = frames;
    return encode_shared(index, slot.generation);
}

bool address_space_shared_map(uint64_t shared_handle,uint32_t caller_pid,uint32_t target_pid,
                              AddressSpaceHandle target,uint64_t virtual_base,
                              uint64_t permissions) noexcept {
    InterruptGuard guard;
    uint32_t shared_index=0U;SharedSlot* shared=nullptr;
    uint32_t space_index=0U;SpaceSlot* space=nullptr;
    if(caller_pid==0U||target_pid==0U||!decode_shared(shared_handle,&shared_index,&shared)||
       !decode(target,&space_index,&space)||!validate_space_ownership(*space))return false;
    bool consumes_grant=false;
    if(caller_pid==shared->owner_pid){
        if(target_pid!=caller_pid&&!process_is_child_pid(caller_pid,target_pid))return false;
    }else{
        if(target_pid!=caller_pid)return false;
        bool granted=false;
        for(uint32_t i=0U;i<shared->grant_count;++i)
            if(shared->grant_pids[i]==caller_pid){granted=true;break;}
        if(!granted)return false;
        consumes_grant=true;
    }
    if((virtual_base&(vmm::kPageSize-1U))!=0U||!valid_user_page(virtual_base,permissions)||
       (permissions&vmm::kGlobal)!=0U||
       shared->page_count>(user_abi::kUserAddressMax-virtual_base+1U)/vmm::kPageSize||
       space->mapping_count>UINT32_MAX-shared->page_count||
       !ensure_mapping_capacity(*space,space->mapping_count+shared->page_count))return false;
    for(uint32_t i=0U;i<space->mapping_count;++i)
        if(space->mappings[i].shared_handle==shared_handle)return false;
    for(uint32_t i=0U;i<shared->page_count;++i){
        const uint64_t address=virtual_base+static_cast<uint64_t>(i)*vmm::kPageSize;
        if(!valid_user_page(address,permissions))return false;
        uint64_t* leaf=nullptr;
        if(!walk_leaf(*space,address,true,&leaf)||(*leaf&kPresent)!=0U)return false;
    }
    const bool enabled=interrupts_disable();uint32_t mapped=0U;
    for(;mapped<shared->page_count;++mapped){
        const uint64_t address=virtual_base+static_cast<uint64_t>(mapped)*vmm::kPageSize;
        uint64_t* leaf=nullptr;
        if(!walk_leaf(*space,address,true,&leaf)||(*leaf&kPresent)!=0U)break;
        const uint64_t entry=vmm::make_page_entry(shared->frames[mapped],permissions);
        if(entry==0U)break;
        *leaf=entry;space->mappings[space->mapping_count++]={address,shared->frames[mapped],shared_handle};
        if(active_slot==space_index)__asm__ volatile("invlpg (%0)"::"r"(address):"memory");
    }
    interrupts_restore(enabled);
    if(mapped==shared->page_count){
        if(consumes_grant){
            for(uint32_t i=0U;i<shared->grant_count;++i)if(shared->grant_pids[i]==caller_pid){
                for(uint32_t j=i+1U;j<shared->grant_count;++j)shared->grant_pids[j-1U]=shared->grant_pids[j];
                shared->grant_pids[--shared->grant_count]=0U;break;
            }
        }
        return true;
    }
    while(mapped!=0U){
        --mapped;(void)address_space_unmap_page(target,virtual_base+static_cast<uint64_t>(mapped)*vmm::kPageSize);
    }
    return false;
}
bool address_space_shared_info(uint64_t shared_handle,uint32_t process_id,
                               uint64_t* mapping_base,uint32_t* page_count,
                               uint32_t* owner_pid) noexcept {
    InterruptGuard guard;
    uint32_t shared_index=0U;SharedSlot* shared=nullptr;
    const AddressSpaceHandle target=process_address_space_by_id(process_id);
    uint32_t space_index=0U;SpaceSlot* space=nullptr;
    if(process_id==0U||mapping_base==nullptr||page_count==nullptr||owner_pid==nullptr||
       target==0U||!decode_shared(shared_handle,&shared_index,&shared)||
       !decode(target,&space_index,&space)||!validate_space_ownership(*space))return false;

    uint32_t found=0U;uint64_t base=0U;uint64_t previous=0U;
    for(uint32_t i=0U;i<space->mapping_count;++i){
        const MappingRecord& mapping=space->mappings[i];
        if(mapping.shared_handle!=shared_handle)continue;
        if(found==0U)base=mapping.virtual_address;
        else if(mapping.virtual_address!=previous+vmm::kPageSize)return false;
        previous=mapping.virtual_address;++found;
    }
    if(found==0U){
        // A shared-memory grant is also a metadata-query capability. This lets
        // recipients validate owner and size before mapping at a fixed VA.
        bool authorized=process_id==shared->owner_pid;
        for(uint32_t i=0U;i<shared->grant_count&&!authorized;++i)
            authorized=shared->grant_pids[i]==process_id;
        if(!authorized)return false;
        *mapping_base=0U;*page_count=shared->page_count;*owner_pid=shared->owner_pid;
        return true;
    }
    if(found!=shared->page_count)return false;
    *mapping_base=base;*page_count=found;*owner_pid=shared->owner_pid;return true;
}
bool address_space_shared_grant(uint64_t shared_handle,uint32_t owner_pid,uint32_t target_pid) noexcept {
    InterruptGuard guard;
    uint32_t index=0U;SharedSlot* shared=nullptr;
    if(owner_pid==0U||target_pid==0U||owner_pid==target_pid||
       process_address_space_by_id(target_pid)==0U||
       !decode_shared(shared_handle,&index,&shared)||shared->owner_pid!=owner_pid)return false;
    for(uint32_t i=0U;i<shared->grant_count;++i)
        if(shared->grant_pids[i]==target_pid)return true;
    if(shared->grant_count>=8U)return false;
    shared->grant_pids[shared->grant_count++]=target_pid;return true;
}

bool address_space_shared_pin(uint64_t shared_handle,uint32_t caller_pid) noexcept {
    InterruptGuard guard;
    uint32_t index=0U;SharedSlot* shared=nullptr;
    if(caller_pid==0U||!decode_shared(shared_handle,&index,&shared)||
       shared->pin_total==UINT32_MAX)return false;
    // A successful recipient map consumes its one-shot grant. The mapping
    // record is therefore the durable proof that this process was authorized
    // to access the object; requiring the consumed grant here made every
    // recipient-side pin fail even though its mapping was valid.
    const AddressSpaceHandle address=process_address_space_by_id(caller_pid);
    uint32_t space_index=0U;SpaceSlot* space=nullptr;
    if(address==0U||!decode(address,&space_index,&space))return false;
    bool mapped=false;
    for(uint32_t i=0U;i<space->mapping_count&&!mapped;++i)
        if(space->mappings[i].shared_handle==shared_handle)mapped=true;
    if(!shared_memory::pin_authorized(shared->owner_pid,caller_pid,mapped))return false;
    uint32_t pin=0U;
    while(pin<8U&&shared->pin_pids[pin]!=0U&&shared->pin_pids[pin]!=caller_pid)++pin;
    if(pin==8U||shared->pin_counts[pin]==UINT32_MAX)return false;
    shared->pin_pids[pin]=caller_pid;++shared->pin_counts[pin];++shared->pin_total;
    return true;
}
bool address_space_shared_unpin(uint64_t shared_handle,uint32_t caller_pid) noexcept {
    InterruptGuard guard;
    uint32_t index=0U;SharedSlot* shared=nullptr;
    if(caller_pid==0U||!decode_shared(shared_handle,&index,&shared))return false;
    for(uint32_t pin=0U;pin<8U;++pin){
        if(shared->pin_pids[pin]!=caller_pid||shared->pin_counts[pin]==0U)continue;
        --shared->pin_counts[pin];--shared->pin_total;
        if(shared->pin_counts[pin]==0U)shared->pin_pids[pin]=0U;
        return true;
    }
    return false;
}
bool address_space_shared_revoke(uint64_t shared_handle,uint32_t owner_pid) noexcept {
    InterruptGuard guard;
    uint32_t shared_index = 0U;
    SharedSlot* shared = nullptr;
    if (owner_pid == 0U || !decode_shared(shared_handle, &shared_index, &shared) ||
        shared->owner_pid != owner_pid || shared->pin_total!=0U) return false;
    for (uint32_t s = 0U; s < space_capacity; ++s) {
        if (!spaces[s].used) continue;
        const AddressSpaceHandle address_space = encode(s, spaces[s].generation);
        for (uint32_t m = 0U; m < spaces[s].mapping_count;) {
            if (spaces[s].mappings[m].shared_handle != shared_handle) {
                ++m;
                continue;
            }
            const uint64_t address = spaces[s].mappings[m].virtual_address;
            if (!address_space_unmap_page(address_space, address)) return false;
        }
    }
    for (uint32_t i = 0U; i < shared->page_count; ++i) {
        if (shared->frames[i] == 0U) continue;
        if (!pmm_free_page(shared->frames[i])) return false;
        shared->frames[i] = 0U;
    }
    if (shared->frames != nullptr && !pmm_heap_release(shared->frames)) return false;
    shared->frames = nullptr;
    shared->owner_pid = 0U;
    shared->page_count = 0U;
    shared->used = false;
    ++shared->generation;
    if (shared->generation == 0U) shared->generation = 1U;
    return true;
}

bool address_space_shared_cleanup_process(uint32_t process_id) noexcept {
    if (process_id == 0U) return false;
    InterruptGuard guard;
    for (uint32_t i = 0U; i < kSharedSlots; ++i) {
        SharedSlot& slot = shared_slots[i];
        if (!slot.used) continue;
        // A terminating process can no longer read its mappings, so retire
        // its own pins before attempting owner revocation or dropping grants.
        for(uint32_t pin=0U;pin<8U;++pin){
            if(slot.pin_pids[pin]==process_id){
                if(slot.pin_counts[pin]>slot.pin_total)return false;
                slot.pin_total-=slot.pin_counts[pin];slot.pin_pids[pin]=0U;slot.pin_counts[pin]=0U;
            }
        }
        if (slot.owner_pid == process_id) {
            const uint64_t handle = encode_shared(i, slot.generation);
            if (!address_space_shared_revoke(handle, process_id)) return false;
            continue;
        }
        // Grants are PID-scoped capabilities. Reclaim them when a recipient
        // exits so service restarts cannot exhaust the bounded grant table.
        for (uint32_t grant = 0U; grant < slot.grant_count;) {
            if (slot.grant_pids[grant] != process_id) {
                ++grant;
                continue;
            }
            for (uint32_t next = grant + 1U; next < slot.grant_count; ++next)
                slot.grant_pids[next - 1U] = slot.grant_pids[next];
            slot.grant_pids[--slot.grant_count] = 0U;
        }
    }
    return true;
}

}

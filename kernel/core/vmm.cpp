#include "sosos/kernel.hpp"
#include "sosos/vmm_paging.hpp"

namespace sosos {
namespace {
using namespace vmm;
constexpr uint64_t kDirectMapLimit = 512ULL * 1024ULL * 1024ULL * 1024ULL;
constexpr uint64_t kPhysicalLimit = 512ULL * 1024ULL * 1024ULL * 1024ULL;
constexpr uint64_t kBootstrapPml4 = 0x90000ULL;
constexpr uint64_t kBootstrapPdpt = 0x91000ULL;
constexpr uint64_t kBootstrapPd = 0x200000ULL;
constexpr uint64_t kBootstrapTableEnd = 0x92000ULL;
constexpr uint64_t kKernelRegionEnd = 0x200000ULL;
constexpr uint64_t kInterruptFlag = 1ULL << 9U;
constexpr uint64_t kCr0WriteProtect = 1ULL << 16U;
constexpr uint64_t kCr0Paging = 1ULL << 31U;
constexpr uint64_t kCr4Pse = 1ULL << 4U;
constexpr uint64_t kCr4Pae = 1ULL << 5U;
constexpr uint64_t kEferLongMode = 1ULL << 8U;
constexpr uint64_t kEferNoExecute = 1ULL << 11U;
constexpr uint64_t kPageFaultExpectedMask = 0x1FULL;

struct Walk {
    uint64_t* pdpt;
    uint64_t* pd;
    uint64_t* pt;
    uint16_t pdpt_index;
    uint16_t pd_index;
};

bool initialized = false;
volatile bool expected_fault_active = false;
volatile uint64_t expected_fault_address = 0;
volatile uint64_t expected_fault_resume = 0;
volatile uint64_t expected_fault_mask = 0;
volatile uint64_t expected_fault_value = 0;
volatile uint64_t expected_fault_count = 0;

extern "C" uint8_t __text_start[];
extern "C" uint8_t __text_end[];
extern "C" uint8_t __rodata_start[];
extern "C" uint8_t __rodata_end[];
extern "C" uint8_t __data_start[];
extern "C" uint8_t __data_end[];
extern "C" uint8_t __bss_start[];
extern "C" uint8_t __bss_end[];

uint64_t read_cr0() noexcept {
    uint64_t value;
    __asm__ volatile("mov %%cr0, %0" : "=r"(value));
    return value;
}
uint64_t read_cr3() noexcept {
    uint64_t value;
    __asm__ volatile("mov %%cr3, %0" : "=r"(value));
    return value;
}
uint64_t read_cr4() noexcept {
    uint64_t value;
    __asm__ volatile("mov %%cr4, %0" : "=r"(value));
    return value;
}
uint64_t read_efer() noexcept {
    uint32_t low;
    uint32_t high;
    constexpr uint32_t kEferMsr = 0xC0000080U;
    __asm__ volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(kEferMsr));
    return (static_cast<uint64_t>(high) << 32U) | low;
}
bool disable_interrupts() noexcept {
    uint64_t flags;
    __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags) : : "memory");
    return (flags & kInterruptFlag) != 0U;
}
void restore_interrupts(bool were_enabled) noexcept {
    if (were_enabled) __asm__ volatile("sti" : : : "memory");
}
void invalidate_page(uint64_t address) noexcept {
    __asm__ volatile("invlpg (%0)" : : "r"(address) : "memory");
}

uint64_t* table_from_entry(uint64_t entry) noexcept {
    if ((entry & kPresent) == 0U || (entry & kLargePage) != 0U) return nullptr;
    const uint64_t physical = entry & kPhysicalAddressMask;
    if (physical == 0U || physical >= kDirectMapLimit) return nullptr;
    return reinterpret_cast<uint64_t*>(physical);
}

uint64_t allocate_table() noexcept {
    const uint64_t physical = pmm_alloc_page_below(kDirectMapLimit);
    if (physical == 0U || physical >= kDirectMapLimit ||
        (physical & (kPageSize - 1U)) != 0U) {
        if (physical != 0U) pmm_free_page(physical);
        return 0U;
    }
    auto* table = reinterpret_cast<uint64_t*>(physical);
    for (uint32_t i = 0; i < 512U; ++i) table[i] = 0U;
    return physical;
}

bool current_pdpt(uint64_t** result, bool user) noexcept {
    if (result == nullptr) return false;
    const uint64_t root_physical = read_cr3() & kPhysicalAddressMask;
    if (root_physical != kBootstrapPml4) return false;
    auto* root = reinterpret_cast<volatile uint64_t*>(root_physical);
    uint64_t root_entry = root[0];
    if ((root_entry & kPresent) == 0U || (root_entry & kLargePage) != 0U) return false;
    const uint64_t pdpt_physical = root_entry & kPhysicalAddressMask;
    if (pdpt_physical != kBootstrapPdpt) return false;
    root_entry |= kWritable;
    root_entry &= ~kNoExecute;
    if (user) root_entry |= kUser;
    root[0] = root_entry;
    *result = reinterpret_cast<uint64_t*>(pdpt_physical);
    return true;
}

bool get_pd(uint64_t* pdpt, uint16_t index, bool create, bool user,
            uint64_t** result) noexcept {
    if (pdpt == nullptr || result == nullptr || index >= 512U) return false;
    uint64_t entry = pdpt[index];
    if ((entry & kPresent) == 0U) {
        if (!create) return false;
        const uint64_t physical = allocate_table();
        if (physical == 0U) return false;
        entry = physical | kPresent | kWritable | (user ? kUser : 0U);
        pdpt[index] = entry;
    } else {
        if ((entry & kLargePage) != 0U) return false;
        entry |= kWritable;
        if (user) entry |= kUser;
        entry &= ~kNoExecute;
        pdpt[index] = entry;
    }
    *result = table_from_entry(entry);
    return *result != nullptr;
}

bool split_large_page(uint64_t* directory_entry) noexcept {
    if (directory_entry == nullptr) return false;
    const uint64_t old_entry = *directory_entry;
    if ((old_entry & (kPresent | kLargePage)) != (kPresent | kLargePage)) return false;
    const uint64_t table_physical = allocate_table();
    if (table_physical == 0U) return false;
    auto* table = reinterpret_cast<uint64_t*>(table_physical);
    for (uint64_t i = 0; i < 512U; ++i) {
        const uint64_t entry = split_large_page_entry(old_entry, i);
        if (entry == 0U) {
            pmm_free_page(table_physical);
            return false;
        }
        table[i] = entry;
    }
    *directory_entry = table_physical | kPresent | kWritable |
                       (old_entry & kUser);
    return true;
}

bool walk_tables(uint64_t virtual_address, bool create_pd, bool create_pt,
                 bool allow_split, bool user, Walk* result) noexcept {
    if (result == nullptr || !valid_virtual_address(virtual_address)) return false;
    uint64_t* pdpt = nullptr;
    if (!current_pdpt(&pdpt, user)) return false;
    const uint16_t pdpt_idx = pdpt_index(virtual_address);
    uint64_t* pd = nullptr;
    if (!get_pd(pdpt, pdpt_idx, create_pd, user, &pd)) return false;

    const uint16_t directory_idx = pd_index(virtual_address);
    uint64_t* directory_entry = &pd[directory_idx];
    uint64_t entry = *directory_entry;
    if ((entry & kPresent) == 0U) {
        if (!create_pt) return false;
        const uint64_t physical = allocate_table();
        if (physical == 0U) return false;
        entry = physical | kPresent | kWritable | (user ? kUser : 0U);
        *directory_entry = entry;
    } else if ((entry & kLargePage) != 0U) {
        if (!allow_split || !split_large_page(directory_entry)) return false;
        entry = *directory_entry;
        if (user) {
            entry |= kUser;
            *directory_entry = entry;
        }
    } else {
        entry |= kWritable;
        if (user) entry |= kUser;
        entry &= ~kNoExecute;
        *directory_entry = entry;
    }

    uint64_t* pt = table_from_entry(entry);
    if (pt == nullptr) return false;
    result->pdpt = pdpt;
    result->pd = pd;
    result->pt = pt;
    result->pdpt_index = pdpt_idx;
    result->pd_index = directory_idx;
    return true;
}

bool table_is_empty(const uint64_t* table) noexcept {
    if (table == nullptr) return true;
    for (uint32_t i = 0; i < 512U; ++i) {
        if ((table[i] & kPresent) != 0U) return false;
    }
    return true;
}
bool is_bootstrap_table(uint64_t physical) noexcept {
    return physical >= kBootstrapPml4 && physical < kBootstrapTableEnd;
}

bool translate_locked(uint64_t virtual_address, uint64_t* physical_address,
                      uint64_t* permissions) noexcept {
    if (!valid_virtual_address(virtual_address) || physical_address == nullptr) return false;
    uint64_t* pdpt = nullptr;
    if (!current_pdpt(&pdpt, false)) return false;
    const uint64_t pdpt_entry = pdpt[pdpt_index(virtual_address)];
    if ((pdpt_entry & kPresent) == 0U) return false;
    if ((pdpt_entry & kLargePage) != 0U) {
        constexpr uint64_t kOneGiBMask = 0x000FFFFFC0000000ULL;
        *physical_address = (pdpt_entry & kOneGiBMask) |
                            (virtual_address & 0x3FFFFFFFULL);
        if (permissions != nullptr) *permissions = pdpt_entry & kPermissionMask;
        return true;
    }
    uint64_t* pd = table_from_entry(pdpt_entry);
    if (pd == nullptr) return false;
    const uint64_t directory_entry = pd[pd_index(virtual_address)];
    if ((directory_entry & kPresent) == 0U) return false;
    if ((directory_entry & kLargePage) != 0U) {
        *physical_address = (directory_entry & kLargePageAddressMask) |
                           (virtual_address & (kLargePageSize - 1U));
        if (permissions != nullptr) *permissions = directory_entry & kPermissionMask;
        return true;
    }
    uint64_t* pt = table_from_entry(directory_entry);
    if (pt == nullptr) return false;
    const uint64_t page_entry = pt[pt_index(virtual_address)];
    if ((page_entry & kPresent) == 0U) return false;
    *physical_address = (page_entry & kPhysicalAddressMask) |
                        (virtual_address & (kPageSize - 1U));
    if (permissions != nullptr) *permissions = page_entry & kPermissionMask;
    return true;
}

bool protect_page_locked(uint64_t virtual_address, uint64_t permissions) noexcept {
    if (!valid_permissions(permissions)) return false;
    Walk walk{};
    if (!walk_tables(virtual_address, false, false, true,
                     (permissions & kUser) != 0U, &walk)) return false;
    uint64_t& entry = walk.pt[pt_index(virtual_address)];
    if ((entry & kPresent) == 0U) return false;
    entry = (entry & kPhysicalAddressMask) | kPresent | permissions;
    invalidate_page(virtual_address);
    return true;
}

bool unmap_page_locked(uint64_t virtual_address, uint64_t* physical_address) noexcept {
    Walk walk{};
    if (!walk_tables(virtual_address, false, false, true, false, &walk)) return false;
    uint64_t& page_entry = walk.pt[pt_index(virtual_address)];
    if ((page_entry & kPresent) == 0U) return false;
    const uint64_t old_entry = page_entry;
    page_entry = 0U;
    invalidate_page(virtual_address);
    if (physical_address != nullptr) *physical_address = old_entry & kPhysicalAddressMask;

    const uint64_t directory_entry = walk.pd[walk.pd_index];
    const uint64_t pt_physical = directory_entry & kPhysicalAddressMask;
    if (table_is_empty(walk.pt) && !is_bootstrap_table(pt_physical)) {
        walk.pd[walk.pd_index] = 0U;
        if (!pmm_free_page(pt_physical)) return false;
        if (table_is_empty(walk.pd)) {
            const uint64_t pd_physical =
                walk.pdpt[walk.pdpt_index] & kPhysicalAddressMask;
            if (!is_bootstrap_table(pd_physical)) {
                walk.pdpt[walk.pdpt_index] = 0U;
                if (!pmm_free_page(pd_physical)) return false;
            }
        }
    }
    return true;
}

bool section_range(uint64_t start, uint64_t end) noexcept {
    return start >= 0x100000ULL && start <= end && end <= kKernelRegionEnd &&
           ((start | end) & (kPageSize - 1U)) == 0U;
}
bool in_section(uint64_t address, uint64_t start, uint64_t end) noexcept {
    return address >= start && address < end;
}
}

bool vmm_validate_boot_mapping() noexcept {
    const uint64_t cr0 = read_cr0();
    const uint64_t cr4 = read_cr4();
    const uint64_t efer = read_efer();
    if ((cr0 & kCr0Paging) == 0U || (cr4 & kCr4Pae) == 0U ||
        (cr4 & kCr4Pse) == 0U || (efer & (kEferLongMode | kEferNoExecute)) !=
                                      (kEferLongMode | kEferNoExecute)) return false;
    if ((read_cr3() & kPhysicalAddressMask) != kBootstrapPml4) return false;
    const auto* pml4 = reinterpret_cast<const volatile uint64_t*>(kBootstrapPml4);
    if ((pml4[0] & 0x3U) != 0x3U ||
        (pml4[0] & kPhysicalAddressMask) != kBootstrapPdpt) return false;
    const auto* pdpt = reinterpret_cast<const volatile uint64_t*>(kBootstrapPdpt);
    for (uint64_t pd_index = 0U; pd_index < 512U; ++pd_index) {
        const uint64_t pdpt_entry = pdpt[pd_index];
        const uint64_t expected_pd = kBootstrapPd + pd_index * kPageSize;
        if ((pdpt_entry & 0x3U) != 0x3U ||
            (pdpt_entry & kPhysicalAddressMask) != expected_pd ||
            (pdpt_entry & kUser) != 0U) return false;
        const auto* pd = reinterpret_cast<const volatile uint64_t*>(expected_pd);
        for (uint64_t leaf = 0U; leaf < 512U; ++leaf) {
            const uint64_t entry = pd[leaf];
            const uint64_t physical = ((pd_index * 512U) + leaf) << 21U;
            const bool expected_nx = physical != 0U;
            if ((entry & 0x83U) != 0x83U ||
                (entry & kLargePageAddressMask) != physical ||
                ((entry & kNoExecute) != 0U) != expected_nx ||
                (entry & kUser) != 0U) return false;
        }
    }
    return true;
}

bool vmm_init() noexcept {
    if (initialized || !vmm_validate_boot_mapping()) return false;
    serial_write("SOSOS: VMM bootstrap page tables validated\n");
    const uint64_t text_start = reinterpret_cast<uint64_t>(__text_start);
    const uint64_t text_end = reinterpret_cast<uint64_t>(__text_end);
    const uint64_t rodata_start = reinterpret_cast<uint64_t>(__rodata_start);
    const uint64_t rodata_end = reinterpret_cast<uint64_t>(__rodata_end);
    const uint64_t data_start = reinterpret_cast<uint64_t>(__data_start);
    const uint64_t data_end = reinterpret_cast<uint64_t>(__data_end);
    const uint64_t bss_start = reinterpret_cast<uint64_t>(__bss_start);
    const uint64_t bss_end = reinterpret_cast<uint64_t>(__bss_end);
    if (!section_range(text_start, text_end) ||
        !section_range(rodata_start, rodata_end) ||
        !section_range(data_start, data_end) ||
        !section_range(bss_start, bss_end) ||
        text_start != 0x100000ULL || text_end > rodata_start ||
        rodata_end > data_start || data_end > bss_start) return false;

    const bool interrupts_were_enabled = disable_interrupts();
    const uint64_t cr0 = read_cr0() | kCr0WriteProtect;
    __asm__ volatile("mov %0, %%cr0" : : "r"(cr0) : "memory");
    serial_write("SOSOS: VMM supervisor write-protect enabled\n");

    bool ok = true;
    for (uint64_t address = 0U; address < kKernelRegionEnd; address += kPageSize) {
        uint64_t permissions = kWritable | kNoExecute;
        if (in_section(address, text_start, text_end)) {
            permissions = 0U;
        } else if (in_section(address, rodata_start, rodata_end)) {
            permissions = kNoExecute;
        }
        if (!protect_page_locked(address, permissions)) {
            ok = false;
            break;
        }
    }

    if (ok) serial_write("SOSOS: VMM kernel section permissions applied\n");

    if (ok) {
        for (uint64_t address = 0U; address < 0x100000ULL; address += kPageSize) {
            if (address >= kBootstrapPml4 && address < kBootstrapTableEnd) continue;
            if (!unmap_page_locked(address, nullptr)) {
                ok = false;
                break;
            }
        }
    }

    if (ok) serial_write("SOSOS: VMM low identity mappings removed\n");

    // These two PDPT windows are reserved for private user mappings and
    // guarded kernel stacks. Remove their bootstrap identity aliases before
    // either subsystem creates its own page tables.
    if (ok) {
        uint64_t* pdpt = nullptr;
        if (!current_pdpt(&pdpt, false)) {
            ok = false;
        } else {
            pdpt[64U] = 0U;
            pdpt[511U] = 0U;
            const uint64_t root = read_cr3();
            __asm__ volatile("mov %0, %%cr3" : : "r"(root) : "memory");
        }
    }
    if (ok) serial_write("SOSOS: VMM user and kernel-stack windows reserved\n");

    uint64_t translated = 0U;
    uint64_t permissions = 0U;
    if (ok && (translate_locked(0U, &translated, nullptr) ||
               translate_locked(0x5000U, &translated, nullptr) ||
               translate_locked(0x6000U, &translated, nullptr) ||
               !translate_locked(kBootstrapPml4, &translated, &permissions) ||
               translated != kBootstrapPml4 ||
               !translate_locked(text_start, &translated, &permissions) ||
               translated != text_start || (permissions & (kWritable | kNoExecute)) != 0U)) {
        ok = false;
    }

    if (ok && (read_cr0() & kCr0WriteProtect) == 0U) ok = false;
    if (ok) {
        initialized = true;
        serial_write("SOSOS: VMM initialization checks passed\n");
    }
    restore_interrupts(interrupts_were_enabled);
    return ok;
}

bool vmm_map_page(uint64_t virtual_address, uint64_t physical_address,
                  uint64_t permissions) noexcept {
    if (!initialized || !valid_virtual_address(virtual_address) ||
        (virtual_address & (kPageSize - 1U)) != 0U ||
        (physical_address & (kPageSize - 1U)) != 0U ||
        physical_address >= kPhysicalLimit || !valid_permissions(permissions)) return false;
    const bool interrupts_were_enabled = disable_interrupts();
    Walk walk{};
    bool ok = walk_tables(virtual_address, true, true, false,
                          (permissions & kUser) != 0U, &walk);
    if (ok) {
        uint64_t& entry = walk.pt[pt_index(virtual_address)];
        if ((entry & kPresent) != 0U) {
            ok = false;
        } else {
            entry = make_page_entry(physical_address, permissions);
            ok = entry != 0U;
            if (ok) invalidate_page(virtual_address);
        }
    }
    restore_interrupts(interrupts_were_enabled);
    return ok;
}

bool vmm_unmap_page(uint64_t virtual_address, uint64_t* physical_address) noexcept {
    if (!initialized || !valid_virtual_address(virtual_address) ||
        (virtual_address & (kPageSize - 1U)) != 0U) return false;
    const bool interrupts_were_enabled = disable_interrupts();
    const bool ok = unmap_page_locked(virtual_address, physical_address);
    restore_interrupts(interrupts_were_enabled);
    return ok;
}

bool vmm_protect_page(uint64_t virtual_address, uint64_t permissions) noexcept {
    if (!initialized || !valid_virtual_address(virtual_address) ||
        (virtual_address & (kPageSize - 1U)) != 0U ||
        !valid_permissions(permissions)) return false;
    const bool interrupts_were_enabled = disable_interrupts();
    const bool ok = protect_page_locked(virtual_address, permissions);
    restore_interrupts(interrupts_were_enabled);
    return ok;
}

bool vmm_translate_page(uint64_t virtual_address, uint64_t* physical_address,
                        uint64_t* permissions) noexcept {
    if (!initialized) return false;
    const bool interrupts_were_enabled = disable_interrupts();
    const bool ok = translate_locked(virtual_address, physical_address, permissions);
    restore_interrupts(interrupts_were_enabled);
    return ok;
}

bool vmm_handle_page_fault(uint64_t fault_address, uint64_t error_code,
                           uint64_t* saved_instruction_pointer) noexcept {
    if (!expected_fault_active || saved_instruction_pointer == nullptr ||
        fault_address != expected_fault_address ||
        (error_code & expected_fault_mask) != expected_fault_value) return false;
    *saved_instruction_pointer = expected_fault_resume;
    expected_fault_active = false;
    expected_fault_count = expected_fault_count + 1U;
    return true;
}

bool vmm_probe_unmapped_write(uint64_t address) noexcept {
    if (!initialized || !valid_virtual_address(address) ||
        (address & (kPageSize - 1U)) != 0U || expected_fault_active) return false;
    const bool interrupts_were_enabled = disable_interrupts();
    uint64_t physical = 0U;
    if (translate_locked(address, &physical, nullptr)) {
        restore_interrupts(interrupts_were_enabled);
        return false;
    }
    const uint64_t previous_fault_count = expected_fault_count;
    expected_fault_address = address;
    expected_fault_mask = kPageFaultExpectedMask;
    expected_fault_value = 0x2U;
    expected_fault_active = true;
    volatile uint64_t* target = reinterpret_cast<volatile uint64_t*>(address);
    volatile uint64_t* resume_slot = &expected_fault_resume;
    __asm__ volatile("leaq 1f(%%rip), %%r11\n\t"
                     "movq %%r11, (%1)\n\t"
                     "movq $0, (%0)\n"
                     "1:"
                     :
                     : "r"(target), "r"(resume_slot)
                     : "r11", "memory");
    const bool recovered = !expected_fault_active &&
                           expected_fault_count == previous_fault_count + 1U;
    restore_interrupts(interrupts_were_enabled);
    return recovered;
}

bool vmm_self_test() noexcept {
    if (!initialized) return false;
    serial_write("SOSOS: VMM self-test started\n");
    constexpr uint64_t kTestVirtualAddress = 64ULL * 1024ULL * 1024ULL * 1024ULL;
    constexpr uint32_t kExpectedReturn = 0x534F534FU;
    const uint64_t frame = pmm_alloc_page_below(kDirectMapLimit);
    if (frame == 0U) return false;
    serial_write("SOSOS: VMM self-test frame allocated\n");

    auto* code = reinterpret_cast<uint8_t*>(frame);
    const uint8_t program[] = {0xB8U, 0x4FU, 0x53U, 0x4FU, 0x53U, 0xC3U};
    for (uint32_t i = 0; i < 6U; ++i) code[i] = program[i];

    bool identity_unmapped = false;
    bool alias_mapped = false;
    bool success = false;
    expected_fault_active = false;
    expected_fault_count = 0U;

    if (!vmm_unmap_page(frame, nullptr)) goto cleanup;
    identity_unmapped = true;
    serial_write("SOSOS: VMM self-test identity alias removed\n");
    if (!vmm_map_page(kTestVirtualAddress, frame, kWritable | kNoExecute | kUser)) {
        goto cleanup;
    }
    alias_mapped = true;
    serial_write("SOSOS: VMM self-test user alias mapped\n");

    {
        uint64_t physical = 0U;
        uint64_t permissions = 0U;
        if (!vmm_translate_page(kTestVirtualAddress + 0x123U, &physical, &permissions) ||
            physical != frame + 0x123U ||
            (permissions & (kWritable | kNoExecute | kUser)) !=
                (kWritable | kNoExecute | kUser)) goto cleanup;
        if (vmm_map_page(kTestVirtualAddress, frame,
                         kWritable | kNoExecute | kUser) ||
            vmm_map_page(kTestVirtualAddress + kPageSize, frame, kWritable)) goto cleanup;
    }

    serial_write("SOSOS: VMM self-test mapping checks passed\n");
    serial_write("SOSOS: VMM self-test applying read-only user mapping\n");
    if (!vmm_protect_page(kTestVirtualAddress, kNoExecute | kUser)) {
        serial_write("SOSOS: VMM self-test protect operation failed\n");
        goto cleanup;
    }
    serial_write("SOSOS: VMM self-test read-only mapping applied\n");
    {
        volatile uint64_t* target =
            reinterpret_cast<volatile uint64_t*>(kTestVirtualAddress);
        volatile uint64_t* resume_slot = &expected_fault_resume;
        const uint64_t value = 0x1122334455667788ULL;
        expected_fault_address = kTestVirtualAddress;
        expected_fault_mask = kPageFaultExpectedMask;
        expected_fault_value = 0x3U;
        expected_fault_active = true;
        serial_write("SOSOS: VMM self-test triggering supervisor write fault\n");
        __asm__ volatile("leaq 1f(%%rip), %%r11\n\t"
                         "movq %%r11, (%2)\n\t"
                         "movq %1, (%0)\n"
                         "1:"
                         :
                         : "r"(target), "r"(value), "r"(resume_slot)
                         : "r11", "memory");
        serial_write("SOSOS: VMM self-test write-protection fault recovered\n");
        const auto* test_code = reinterpret_cast<const volatile uint8_t*>(kTestVirtualAddress);
        if (expected_fault_active || expected_fault_count != 1U ||
            test_code[0] != program[0]) goto cleanup;
    }

    {
        const uint64_t target = kTestVirtualAddress;
        volatile uint64_t* resume_slot = &expected_fault_resume;
        expected_fault_address = kTestVirtualAddress;
        expected_fault_mask = kPageFaultExpectedMask;
        expected_fault_value = 0x11U;
        expected_fault_active = true;
        __asm__ volatile("leaq 1f(%%rip), %%r11\n\t"
                         "movq %%r11, (%1)\n\t"
                         "jmp *%0\n"
                         "1:"
                         :
                         : "r"(target), "r"(resume_slot)
                         : "r11", "memory");
        if (expected_fault_active || expected_fault_count != 2U) goto cleanup;
        serial_write("SOSOS: VMM self-test NX fault recovered\n");
    }

    if (!vmm_protect_page(kTestVirtualAddress, kUser)) goto cleanup;
    {
        using TestFunction = uint32_t (*)();
        const auto function = reinterpret_cast<TestFunction>(kTestVirtualAddress);
        if (function() != kExpectedReturn) goto cleanup;
        serial_write("SOSOS: VMM self-test executable mapping passed\n");
    }

    {
        uint64_t physical = 0U;
        uint64_t permissions = 0U;
        if (!vmm_translate_page(kTestVirtualAddress, &physical, &permissions) ||
            physical != frame || (permissions & (kWritable | kNoExecute | kUser)) != kUser) {
            goto cleanup;
        }
    }

    {
        uint64_t unmapped_physical = 0U;
        if (!vmm_unmap_page(kTestVirtualAddress, &unmapped_physical) ||
            unmapped_physical != frame) goto cleanup;
        alias_mapped = false;
    }
    serial_write("SOSOS: VMM self-test user alias unmapped\n");
    if (!vmm_map_page(frame, frame, kWritable | kNoExecute)) goto cleanup;
    identity_unmapped = false;
    serial_write("SOSOS: VMM self-test identity mapping restored\n");
    if (!pmm_free_page(frame)) return false;
    success = true;

cleanup:
    expected_fault_active = false;
    if (alias_mapped) vmm_unmap_page(kTestVirtualAddress, nullptr);
    if (identity_unmapped) {
        if (!vmm_map_page(frame, frame, kWritable | kNoExecute)) return false;
    }
    if (!success && !pmm_free_page(frame)) return false;
    return success;
}
}

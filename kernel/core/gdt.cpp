#include "sosos/kernel.hpp"

namespace sosos {
namespace {
constexpr uint16_t kKernelCodeSelector = 0x18U;
constexpr uint16_t kKernelDataSelector = 0x20U;

// Preserve the selector layout established by the BIOS bootstrap GDT. The
// descriptor table itself lives in the kernel's read-only image section.
alignas(16) const uint64_t gdt[] = {
    0x0000000000000000ULL,
    0x00CF9A000000FFFFULL, // 32-bit ring-0 code
    0x00CF92000000FFFFULL, // ring-0 data
    0x00AF9A000000FFFFULL, // 64-bit ring-0 code
    0x00CF92000000FFFFULL  // ring-0 data
};

struct __attribute__((packed)) Gdtr {
    uint16_t limit;
    uint64_t base;
};

static_assert(sizeof(gdt) == 5U * sizeof(uint64_t));
static_assert(sizeof(Gdtr) == 10U);
}

bool gdt_init() noexcept {
    const Gdtr descriptor{
        static_cast<uint16_t>(sizeof(gdt) - 1U),
        reinterpret_cast<uint64_t>(gdt)
    };

    // LGDT changes the descriptor-table base but does not reload the hidden
    // CS cache. A far return reloads CS using the preserved 64-bit selector.
    // Reload data selectors too, so no segment cache depends on the old GDT.
    __asm__ volatile(
        "lgdt %0\n\t"
        "pushq $0x18\n\t"
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"
        "lretq\n\t"
        "1:\n\t"
        "movw $0x20, %%ax\n\t"
        "movw %%ax, %%ds\n\t"
        "movw %%ax, %%es\n\t"
        "movw %%ax, %%ss\n\t"
        "movw %%ax, %%fs\n\t"
        "movw %%ax, %%gs\n\t"
        :
        : "m"(descriptor)
        : "rax", "memory"
    );

    Gdtr loaded{};
    uint16_t code_selector = 0U;
    uint16_t data_selector = 0U;
    uint16_t stack_selector = 0U;
    __asm__ volatile("sgdt %0" : "=m"(loaded));
    __asm__ volatile("mov %%cs, %0" : "=r"(code_selector));
    __asm__ volatile("mov %%ds, %0" : "=r"(data_selector));
    __asm__ volatile("mov %%ss, %0" : "=r"(stack_selector));

    return loaded.base == reinterpret_cast<uint64_t>(gdt) &&
           loaded.limit == sizeof(gdt) - 1U &&
           code_selector == kKernelCodeSelector &&
           data_selector == kKernelDataSelector &&
           stack_selector == kKernelDataSelector;
}
}

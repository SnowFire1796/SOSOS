#include "sosos/kernel.hpp"
#include "sosos/tss.hpp"

extern "C" {
extern uint64_t kernel_gdt[];
extern uint8_t boot_stack[];
extern uint8_t boot_stack_top[];
void gdt_load() noexcept;
}

namespace {
constexpr uint64_t kIstStackSize = 8192U;
alignas(4096) uint8_t double_fault_stack[kIstStackSize];
alignas(4096) uint8_t nmi_stack[kIstStackSize];
alignas(4096) uint8_t machine_check_stack[kIstStackSize];

alignas(16) sosos::Tss64 kernel_tss{};
bool tss_loaded = false;

uint64_t stack_top(const uint8_t* base, uint64_t size) noexcept {
    uint64_t top = reinterpret_cast<uint64_t>(base) + size;
    top &= ~0xFULL;
    return top;
}

bool is_canonical_48(uint64_t address) noexcept {
    const uint64_t upper = address >> 48U;
    const bool sign_bit = (address & (1ULL << 47U)) != 0U;
    return sign_bit ? upper == 0xFFFFU : upper == 0U;
}

bool contains_stack_top(uint64_t top, const uint8_t* base,
                        uint64_t size) noexcept {
    const uint64_t begin = reinterpret_cast<uint64_t>(base);
    return top > begin && top <= begin + size && (top & 0xFULL) == 0U;
}
}

namespace sosos {
bool tss_init() noexcept {
    if (tss_loaded) return tss_self_test();

    kernel_tss = Tss64{};
    kernel_tss.rsp0 = reinterpret_cast<uint64_t>(boot_stack_top);
    kernel_tss.ist1 = stack_top(double_fault_stack, kIstStackSize);
    kernel_tss.ist2 = stack_top(nmi_stack, kIstStackSize);
    kernel_tss.ist3 = stack_top(machine_check_stack, kIstStackSize);
    kernel_tss.iomap_base = static_cast<uint16_t>(sizeof(Tss64));

    constexpr uint32_t tss_limit = static_cast<uint32_t>(sizeof(Tss64) - 1U);
    const TssDescriptorWords descriptor = make_tss_descriptor(
        reinterpret_cast<uint64_t>(&kernel_tss), tss_limit);
    kernel_gdt[kTssGdtIndex] = descriptor.low;
    kernel_gdt[kTssGdtIndex + 1U] = descriptor.high;

    gdt_load();
    uint16_t task_register = 0U;
    __asm__ volatile("str %0" : "=r"(task_register));
    tss_loaded = task_register == kTssSelector;
    return tss_loaded;
}

uint64_t tss_rsp0() noexcept {
    return tss_loaded ? kernel_tss.rsp0 : 0U;
}

bool tss_set_rsp0(uint64_t stack_pointer) noexcept {
    if (!tss_loaded || stack_pointer == 0U ||
        !is_canonical_48(stack_pointer) || (stack_pointer & 0xFULL) != 0U) {
        return false;
    }
    kernel_tss.rsp0 = stack_pointer;
    return true;
}

bool tss_self_test() noexcept {
    if (!tss_loaded) return false;

    uint16_t task_register = 0U;
    __asm__ volatile("str %0" : "=r"(task_register));
    const TssDescriptorWords descriptor{
        kernel_gdt[kTssGdtIndex], kernel_gdt[kTssGdtIndex + 1U]};
    const uint64_t descriptor_access = (descriptor.low >> 40U) & 0xFFULL;
    const uint64_t expected_rsp0 = reinterpret_cast<uint64_t>(boot_stack_top);
    const uint64_t saved_rsp0 = kernel_tss.rsp0;

    if (task_register != kTssSelector ||
        tss_descriptor_base(descriptor) != reinterpret_cast<uint64_t>(&kernel_tss) ||
        tss_descriptor_limit(descriptor) != sizeof(Tss64) - 1U ||
        descriptor_access != 0x8BULL ||
        kernel_gdt[5] != kUserCodeDescriptor ||
        kernel_gdt[6] != kUserDataDescriptor ||
        kernel_tss.iomap_base != sizeof(Tss64) ||
        saved_rsp0 != expected_rsp0 ||
        !contains_stack_top(saved_rsp0, boot_stack, 16384U) ||
        !contains_stack_top(kernel_tss.ist1, double_fault_stack, kIstStackSize) ||
        !contains_stack_top(kernel_tss.ist2, nmi_stack, kIstStackSize) ||
        !contains_stack_top(kernel_tss.ist3, machine_check_stack, kIstStackSize)) {
        return false;
    }

    if (!tss_set_rsp0(saved_rsp0) || tss_set_rsp0(saved_rsp0 + 1U) ||
        kernel_tss.rsp0 != saved_rsp0) {
        return false;
    }
    return true;
}
}

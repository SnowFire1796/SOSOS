#ifndef SOSOS_KERNEL_STACK_HPP
#define SOSOS_KERNEL_STACK_HPP
#include <stdint.h>
namespace sosos {
inline constexpr uint64_t kKernelStackPageSize=4096ULL;
inline constexpr uint64_t kKernelStackUsablePages=2ULL;
inline constexpr uint64_t kKernelStackRegionSize=16384ULL;
inline constexpr uint64_t kKernelStackRegionStride=0x10000ULL;
inline constexpr uint64_t kKernelStackVirtualBase=0x0000007FC0000000ULL;
inline constexpr uint32_t kKernelStackSlotCount=16384U;
constexpr uint64_t kernel_stack_region_base(uint32_t slot) noexcept {
 return slot<kKernelStackSlotCount?kKernelStackVirtualBase+static_cast<uint64_t>(slot)*kKernelStackRegionStride:0ULL;
}
constexpr uint64_t kernel_stack_guard_low(uint32_t slot) noexcept{return kernel_stack_region_base(slot);}
constexpr uint64_t kernel_stack_usable_base(uint32_t slot) noexcept {
 const uint64_t base=kernel_stack_region_base(slot);return base==0ULL?0ULL:base+kKernelStackPageSize;
}
constexpr uint64_t kernel_stack_top(uint32_t slot) noexcept {
 const uint64_t base=kernel_stack_region_base(slot);return base==0ULL?0ULL:base+3ULL*kKernelStackPageSize;
}
constexpr uint64_t kernel_stack_guard_high(uint32_t slot) noexcept{return kernel_stack_top(slot);}
constexpr uint64_t kernel_stack_usable_page(uint32_t slot,uint32_t page) noexcept {
 const uint64_t base=kernel_stack_usable_base(slot);
 return base==0ULL||page>=kKernelStackUsablePages?0ULL:base+static_cast<uint64_t>(page)*kKernelStackPageSize;
}
static_assert(kKernelStackRegionSize==4ULL*kKernelStackPageSize);
static_assert(kernel_stack_region_base(0U)==kKernelStackVirtualBase);
static_assert(kernel_stack_usable_base(0U)==kKernelStackVirtualBase+4096ULL);
static_assert(kernel_stack_top(0U)==kKernelStackVirtualBase+12288ULL);
static_assert(kernel_stack_region_base(1U)-kernel_stack_region_base(0U)==kKernelStackRegionStride);
static_assert(kernel_stack_region_base(0U)<0x0000008000000000ULL);
static_assert(kernel_stack_region_base(kKernelStackSlotCount-1U)+kKernelStackRegionStride<=0x0000008000000000ULL);
}
#endif

#include "sosos/kernel_stack.hpp"
#include "sosos/vmm_paging.hpp"
#include <cstdlib>
#include <iostream>
int main() {
 using namespace sosos;
 if(kKernelStackPageSize!=4096ULL||kKernelStackUsablePages!=2ULL||kKernelStackRegionSize!=4ULL*4096ULL||
    kernel_stack_region_base(kKernelStackSlotCount)!=0ULL)return EXIT_FAILURE;
 for(uint32_t slot=0U;slot<kKernelStackSlotCount;++slot){
  const uint64_t region=kernel_stack_region_base(slot),usable=kernel_stack_usable_base(slot);
  const uint64_t top=kernel_stack_top(slot),high=kernel_stack_guard_high(slot);
  if(region==0ULL||kernel_stack_guard_low(slot)!=region||usable!=region+4096ULL||
     kernel_stack_usable_page(slot,0U)!=usable||kernel_stack_usable_page(slot,1U)!=usable+4096ULL||
     kernel_stack_usable_page(slot,2U)!=0ULL||top!=usable+8192ULL||high!=top||
     high+4096ULL!=region+kKernelStackRegionSize||vmm::pml4_index(usable)!=0U||
     vmm::pdpt_index(usable)!=256U||(usable&4095ULL)!=0ULL)return EXIT_FAILURE;
  if(slot!=0U&&region-kernel_stack_region_base(slot-1U)!=kKernelStackRegionStride)return EXIT_FAILURE;
 }
 std::cout<<"PASS: guarded kernel-stack virtual layout and address-space indices\n";
 return EXIT_SUCCESS;
}

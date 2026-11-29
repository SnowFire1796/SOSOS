#include "sosos/kernel.hpp"
#include "sosos/tss.hpp"
#include "sosos/address_space.hpp"
#include "sosos/process.hpp"
extern "C" {
extern uint64_t kernel_gdt[];
extern uint8_t boot_stack[];
extern uint8_t boot_stack_top[];
void gdt_load() noexcept;
}
namespace {
constexpr uint64_t kIstStackSize=8192U;
alignas(4096) uint8_t double_fault_stack[kIstStackSize];
alignas(4096) uint8_t nmi_stack[kIstStackSize];
alignas(4096) uint8_t machine_check_stack[kIstStackSize];
alignas(16) sosos::Tss64 kernel_tss{};
bool tss_loaded=false;
uint64_t stack_top(const uint8_t* base,uint64_t size) noexcept {
 uint64_t top=reinterpret_cast<uint64_t>(base)+size; return top&~0xFULL;
}
bool is_canonical_48(uint64_t address) noexcept {
 const uint64_t upper=address>>48U; const bool sign=(address&(1ULL<<47U))!=0U;
 return sign?upper==0xFFFFU:upper==0U;
}
bool contains_stack_top(uint64_t top,const uint8_t* base,uint64_t size) noexcept {
 const uint64_t begin=reinterpret_cast<uint64_t>(base);
 return top>begin&&top<=begin+size&&(top&0xFULL)==0U;
}
}
namespace sosos {
bool tss_init() noexcept {
 if(tss_loaded) return tss_self_test();
 kernel_tss=Tss64{}; kernel_tss.rsp0=reinterpret_cast<uint64_t>(boot_stack_top);
 kernel_tss.ist1=stack_top(double_fault_stack,kIstStackSize);
 kernel_tss.ist2=stack_top(nmi_stack,kIstStackSize);
 kernel_tss.ist3=stack_top(machine_check_stack,kIstStackSize);
 kernel_tss.iomap_base=static_cast<uint16_t>(sizeof(Tss64));
 constexpr uint32_t limit=static_cast<uint32_t>(sizeof(Tss64)-1U);
 const TssDescriptorWords descriptor=make_tss_descriptor(reinterpret_cast<uint64_t>(&kernel_tss),limit);
 kernel_gdt[kTssGdtIndex]=descriptor.low; kernel_gdt[kTssGdtIndex+1U]=descriptor.high;
 gdt_load(); uint16_t tr=0U; __asm__ volatile("str %0":"=r"(tr)); tss_loaded=tr==kTssSelector;
 return tss_loaded;
}
uint64_t tss_rsp0() noexcept { return tss_loaded?kernel_tss.rsp0:0U; }
bool tss_set_rsp0(uint64_t stack_pointer) noexcept {
 if(!tss_loaded||stack_pointer==0U||!is_canonical_48(stack_pointer)||(stack_pointer&0xFULL)!=0U) return false;
 kernel_tss.rsp0=stack_pointer; return true;
}
bool tss_self_test() noexcept {
 if(!tss_loaded) return false;
 uint16_t tr=0U; __asm__ volatile("str %0":"=r"(tr));
 const TssDescriptorWords d{kernel_gdt[kTssGdtIndex],kernel_gdt[kTssGdtIndex+1U]};
 const uint64_t access=(d.low>>40U)&0xFFULL;
 const uint64_t rsp0=reinterpret_cast<uint64_t>(boot_stack_top),saved=kernel_tss.rsp0;
 if(tr!=kTssSelector||tss_descriptor_base(d)!=reinterpret_cast<uint64_t>(&kernel_tss)||
    tss_descriptor_limit(d)!=sizeof(Tss64)-1U||access!=0x8BULL||
    kernel_gdt[5]!=kUserCodeDescriptor||kernel_gdt[6]!=kUserDataDescriptor||
    kernel_tss.iomap_base!=sizeof(Tss64)||saved!=rsp0||
    !contains_stack_top(saved,boot_stack,16384U)||
    !contains_stack_top(kernel_tss.ist1,double_fault_stack,kIstStackSize)||
    !contains_stack_top(kernel_tss.ist2,nmi_stack,kIstStackSize)||
    !contains_stack_top(kernel_tss.ist3,machine_check_stack,kIstStackSize)) return false;
 return tss_set_rsp0(saved)&&!tss_set_rsp0(saved+1U)&&kernel_tss.rsp0==saved;
}
}
extern "C" bool sosos_set_user_rsp0(uint64_t stack_pointer) noexcept {
 uint64_t flags;__asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
 const bool ok=sosos::tss_set_rsp0(stack_pointer)&&sosos::scheduler_set_current_user_rsp0(stack_pointer);
 if((flags&(1ULL<<9U))!=0U)__asm__ volatile("sti":::"memory");
 return ok;
}
extern "C" uint64_t sosos_user_exit_cleanup() noexcept {
 (void)sosos::address_space_activate_kernel();
 return sosos::process_current_exit_code();
}

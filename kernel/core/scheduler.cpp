#include "sosos/kernel.hpp"
#include "sosos/kernel_stack.hpp"
#include "sosos/vmm_paging.hpp"
namespace sosos {
namespace {
constexpr uint32_t kTaskCount=2U,kBootstrapIndex=kTaskCount;
constexpr uint64_t kTaskQuantumTicks=3U,kDirectMapLimit=0x40000000ULL;
enum class State:uint8_t{Ready,Running,Done};
using TaskEntry=void(*)() noexcept;
struct Task {
 InterruptFrame* volatile saved_frame;
 uint64_t stack_top;
 uint64_t physical_pages[kKernelStackUsablePages];
 uint32_t mapped_pages;
 volatile State state;
 TaskEntry entry;
};
Task tasks[kTaskCount+1U];
volatile uint32_t current_index=kBootstrapIndex;
volatile bool scheduler_active=false;
uint64_t task_a_runs=0U,task_b_runs=0U,context_switches=0U;
extern "C" uint8_t boot_stack_top[];
uint64_t bootstrap_stack_top() noexcept{return reinterpret_cast<uint64_t>(boot_stack_top);}
bool all_test_tasks_done() noexcept{return tasks[0].state==State::Done&&tasks[1].state==State::Done;}
void rollback_task_stack(Task& task,uint32_t slot) noexcept {
 for(uint32_t page=0U;page<task.mapped_pages;++page){
  uint64_t frame=0U;
  if(vmm_unmap_page(kernel_stack_usable_page(slot,page),&frame)&&frame==task.physical_pages[page])pmm_free_page(frame);
  task.physical_pages[page]=0U;
 }
 task.mapped_pages=0U;task.stack_top=0U;
}
bool allocate_task_stack(Task& task,uint32_t slot) noexcept {
 if(slot>=kTaskCount||kernel_stack_region_base(slot)==0U)return false;
 task.mapped_pages=0U;task.stack_top=kernel_stack_top(slot);
 for(uint32_t page=0U;page<kKernelStackUsablePages;++page){
  const uint64_t physical=pmm_alloc_page_below(kDirectMapLimit);
  if(physical==0U){rollback_task_stack(task,slot);return false;}
  auto* memory=reinterpret_cast<uint64_t*>(physical);
  for(uint32_t word=0U;word<512U;++word)memory[word]=0U;
  if(!vmm_map_page(kernel_stack_usable_page(slot,page),physical,vmm::kWritable|vmm::kNoExecute)){
   pmm_free_page(physical);rollback_task_stack(task,slot);return false;
  }
  task.physical_pages[page]=physical;++task.mapped_pages;
 }
 return true;
}
[[noreturn]] void task_exit() noexcept {
 const uint32_t index=current_index;if(index<kTaskCount)tasks[index].state=State::Done;
 for(;;)__asm__ volatile("sti; hlt"::: "memory");
}
void task_a() noexcept {
 const uint64_t deadline=timer_ticks()+kTaskQuantumTicks;
 while(timer_ticks()<deadline)__atomic_add_fetch(&task_a_runs,1ULL,__ATOMIC_RELAXED);
}
void task_b() noexcept {
 const uint64_t deadline=timer_ticks()+kTaskQuantumTicks;
 while(timer_ticks()<deadline)__atomic_add_fetch(&task_b_runs,1ULL,__ATOMIC_RELAXED);
}
[[noreturn]] void task_trampoline() noexcept {
 const uint32_t index=current_index;
 if(index>=kTaskCount){for(;;)__asm__ volatile("cli; hlt"::: "memory");}
 const TaskEntry entry=tasks[index].entry;if(entry!=nullptr)entry();task_exit();
}
void prepare_task(Task& task,TaskEntry entry) noexcept {
 uintptr_t sp=static_cast<uintptr_t>(task.stack_top);sp&=~static_cast<uintptr_t>(0xFU);sp-=8U;
 auto* frame=reinterpret_cast<InterruptFrame*>(sp-sizeof(InterruptFrame));
 *frame=InterruptFrame{};frame->vector=32U;frame->rip=reinterpret_cast<uint64_t>(&task_trampoline);
 frame->cs=kKernelCodeSelector;frame->rflags=0x202U;frame->rsp=static_cast<uint64_t>(sp);frame->ss=kKernelDataSelector;
 task.saved_frame=frame;task.state=State::Ready;task.entry=entry;
}
uint32_t choose_next_task(uint32_t previous) noexcept {
 if(previous==kBootstrapIndex){if(tasks[0].state==State::Ready)return 0U;if(tasks[1].state==State::Ready)return 1U;}
 else{const uint32_t other=previous^1U;if(tasks[other].state==State::Ready)return other;if(tasks[previous].state==State::Ready)return previous;}
 if(tasks[kBootstrapIndex].state==State::Ready||tasks[kBootstrapIndex].state==State::Running)return kBootstrapIndex;
 return previous;
}
uint64_t stack_top_for(uint32_t index) noexcept{return index==kBootstrapIndex?bootstrap_stack_top():tasks[index].stack_top;}
}
bool scheduler_init() noexcept {
 if(!allocate_task_stack(tasks[0],0U))return false;
 if(!allocate_task_stack(tasks[1],1U)){rollback_task_stack(tasks[0],0U);return false;}
 prepare_task(tasks[0],task_a);prepare_task(tasks[1],task_b);
 tasks[kBootstrapIndex].saved_frame=nullptr;tasks[kBootstrapIndex].stack_top=bootstrap_stack_top();
 tasks[kBootstrapIndex].mapped_pages=0U;tasks[kBootstrapIndex].state=State::Ready;tasks[kBootstrapIndex].entry=nullptr;
 current_index=kBootstrapIndex;scheduler_active=false;
 __atomic_store_n(&task_a_runs,0ULL,__ATOMIC_RELAXED);__atomic_store_n(&task_b_runs,0ULL,__ATOMIC_RELAXED);
 __atomic_store_n(&context_switches,0ULL,__ATOMIC_RELAXED);
 return tss_set_rsp0(bootstrap_stack_top());
}
bool scheduler_stack_self_test() noexcept {
 if(tss_rsp0()!=bootstrap_stack_top())return false;
 for(uint32_t slot=0U;slot<kTaskCount;++slot){
  Task& task=tasks[slot];uint64_t guard_physical=0U;
  if(task.mapped_pages!=kKernelStackUsablePages||task.stack_top!=kernel_stack_top(slot)||
     vmm_translate_page(kernel_stack_guard_low(slot),&guard_physical)||
     vmm_translate_page(kernel_stack_guard_high(slot),&guard_physical))return false;
  for(uint32_t page=0U;page<kKernelStackUsablePages;++page){
   uint64_t physical=0U,permissions=0U;
   if(!vmm_translate_page(kernel_stack_usable_page(slot,page),&physical,&permissions)||
      physical!=task.physical_pages[page]||
      (permissions&(vmm::kWritable|vmm::kNoExecute|vmm::kUser))!=(vmm::kWritable|vmm::kNoExecute))return false;
  }
  if(!vmm_probe_unmapped_write(kernel_stack_guard_low(slot))||!vmm_probe_unmapped_write(kernel_stack_guard_high(slot)))return false;
  if(!tss_set_rsp0(task.stack_top)||tss_rsp0()!=task.stack_top||
     tss_set_rsp0(task.stack_top+1U)||tss_set_rsp0(0x0000800000000000ULL)||tss_rsp0()!=task.stack_top)return false;
 }
 return tss_set_rsp0(bootstrap_stack_top())&&tss_rsp0()==bootstrap_stack_top();
}
void scheduler_start() noexcept {
 tasks[kBootstrapIndex].state=State::Running;current_index=kBootstrapIndex;
 if(!tss_set_rsp0(bootstrap_stack_top()))return;
 scheduler_active=true;while(!all_test_tasks_done())__asm__ volatile("sti; hlt"::: "memory");scheduler_active=false;
}
InterruptFrame* scheduler_timer_interrupt(InterruptFrame* frame) noexcept {
 scheduler_tick();if(!scheduler_active||frame==nullptr)return frame;
 const uint32_t previous=current_index;if(previous>kBootstrapIndex)return frame;
 Task& outgoing=tasks[previous];
 if(outgoing.state==State::Running){outgoing.saved_frame=frame;outgoing.state=State::Ready;}
 const uint32_t next=choose_next_task(previous);
 if(next>kBootstrapIndex){outgoing.state=State::Running;return frame;}
 Task& incoming=tasks[next];
 if(incoming.saved_frame==nullptr){outgoing.state=State::Running;return frame;}
 if(next!=previous&&!tss_set_rsp0(stack_top_for(next))){outgoing.state=State::Running;return frame;}
 incoming.state=State::Running;current_index=next;
 if(next!=previous)__atomic_add_fetch(&context_switches,1ULL,__ATOMIC_RELAXED);
 return incoming.saved_frame;
}
bool scheduler_self_test() noexcept {
 return all_test_tasks_done()&&__atomic_load_n(&task_a_runs,__ATOMIC_RELAXED)>0U&&
 __atomic_load_n(&task_b_runs,__ATOMIC_RELAXED)>0U&&__atomic_load_n(&context_switches,__ATOMIC_RELAXED)>=4U;
}
}

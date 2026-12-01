#include "sosos/keyboard.hpp"
namespace sosos {
namespace {
constexpr uint32_t kQueueCapacity=128U;
constexpr uint32_t kQueueMask=kQueueCapacity-1U;
uint8_t queue[kQueueCapacity]{};
uint32_t head=0U;
uint32_t tail=0U;
uint64_t dropped=0U;
inline uint8_t in8(uint16_t port) noexcept {
 uint8_t value=0U;
 __asm__ volatile("inb %1,%0":"=a"(value):"Nd"(port));
 return value;
}
inline void out8(uint16_t port,uint8_t value) noexcept {
 __asm__ volatile("outb %0,%1"::"a"(value),"Nd"(port));
}
bool wait_input_clear() noexcept {
 for(uint32_t i=0U;i<100000U;++i)if((in8(0x64U)&0x02U)==0U)return true;
 return false;
}
bool wait_output_full() noexcept {
 for(uint32_t i=0U;i<100000U;++i)if((in8(0x64U)&0x01U)!=0U)return true;
 return false;
}
}
bool keyboard_init() noexcept {
 __atomic_store_n(&head,0U,__ATOMIC_RELAXED);
 __atomic_store_n(&tail,0U,__ATOMIC_RELAXED);
 __atomic_store_n(&dropped,static_cast<uint64_t>(0U),__ATOMIC_RELAXED);
 for(uint32_t i=0U;i<100000U&&(in8(0x64U)&0x01U)!=0U;++i)(void)in8(0x60U);
 if(!wait_input_clear())return false;
 out8(0x64U,0x20U);
 if(!wait_output_full())return false;
 uint8_t config=in8(0x60U);
 config=static_cast<uint8_t>((config|0x41U)&0xEFU);
 if(!wait_input_clear())return false;
 out8(0x64U,0x60U);
 if(!wait_input_clear())return false;
 out8(0x60U,config);
 if(!wait_input_clear())return false;
 out8(0x64U,0xAEU);
 return wait_input_clear();
}
void keyboard_interrupt() noexcept {
 const uint8_t status=in8(0x64U);
 if((status&0x01U)==0U||(status&0x20U)!=0U)return;
 const uint8_t value=in8(0x60U);
 const uint32_t current=__atomic_load_n(&head,__ATOMIC_RELAXED);
 const uint32_t consumed=__atomic_load_n(&tail,__ATOMIC_ACQUIRE);
 if(current-consumed>=kQueueCapacity){
  __atomic_add_fetch(&dropped,static_cast<uint64_t>(1U),__ATOMIC_RELAXED);
  return;
 }
 queue[current&kQueueMask]=value;
 __atomic_store_n(&head,current+1U,__ATOMIC_RELEASE);
}
uint32_t keyboard_read_scancodes(uint8_t* output,uint32_t capacity) noexcept {
 if(output==nullptr||capacity==0U)return 0U;
 const uint32_t current_tail=__atomic_load_n(&tail,__ATOMIC_RELAXED);
 const uint32_t current_head=__atomic_load_n(&head,__ATOMIC_ACQUIRE);
 uint32_t count=current_head-current_tail;
 if(count>capacity)count=capacity;
 for(uint32_t i=0U;i<count;++i)output[i]=queue[(current_tail+i)&kQueueMask];
 __atomic_store_n(&tail,current_tail+count,__ATOMIC_RELEASE);
 return count;
}
uint64_t keyboard_dropped_scancodes() noexcept {
 return __atomic_load_n(&dropped,__ATOMIC_RELAXED);
}
}

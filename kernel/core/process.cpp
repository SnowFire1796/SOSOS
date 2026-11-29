#include "sosos/process.hpp"
#include "sosos/kernel.hpp"
#include "sosos/tss.hpp"
#include "sosos/user_abi.hpp"
#include "sosos/vmm_paging.hpp"

namespace sosos {
namespace {
constexpr uint32_t kProcessCapacity=4U;
constexpr uint64_t kUserStackTop=kUserStackAddress+vmm::kPageSize;
struct ProcessSlot {
 bool used; bool exited; bool expect_isolation_fault; bool isolation_fault_seen;
 uint32_t generation; uint32_t process_id; AddressSpaceHandle address_space; int64_t exit_code;
};
ProcessSlot processes[kProcessCapacity]{};
int32_t current_slot=-1;
uint32_t next_process_id=1U;
bool decode(ProcessHandle handle,uint32_t* index,ProcessSlot** process) noexcept {
 const uint32_t encoded=static_cast<uint32_t>(handle);
 const uint32_t generation=static_cast<uint32_t>(handle>>32U);
 if(handle==0U||encoded==0U||encoded>kProcessCapacity||generation==0U||
    index==nullptr||process==nullptr) return false;
 const uint32_t i=encoded-1U;
 if(!processes[i].used||processes[i].generation!=generation) return false;
 *index=i; *process=&processes[i]; return true;
}
ProcessHandle encode(uint32_t index,uint32_t generation) noexcept {
 return (static_cast<uint64_t>(generation)<<32U)|(static_cast<uint64_t>(index)+1ULL);
}
}
ProcessHandle process_create(const uint8_t* image,uint64_t image_size,
                             bool map_private_secret,bool expect_isolation_fault) noexcept {
 if(image==nullptr||image_size==0U||image_size>vmm::kPageSize||current_slot>=0) return 0U;
 uint32_t index=kProcessCapacity;
 for(uint32_t i=0U;i<kProcessCapacity;++i) if(!processes[i].used){index=i;break;}
 if(index==kProcessCapacity) return 0U;
 ProcessSlot& process=processes[index];
 if(process.generation==0U) process.generation=1U;
 const AddressSpaceHandle space=address_space_create();
 if(space==0U) return 0U;
 const uint64_t rw_user_nx=vmm::kUser|vmm::kWritable|vmm::kNoExecute;
 bool ok=address_space_allocate_page(space,kUserCodeAddress,rw_user_nx)&&
         address_space_allocate_page(space,kUserDataAddress,rw_user_nx)&&
         address_space_allocate_page(space,kUserStackAddress,rw_user_nx);
 if(ok&&map_private_secret) ok=address_space_allocate_page(space,kUserSecretAddress,rw_user_nx);
 if(ok) ok=address_space_copy_to_user(space,kUserCodeAddress,image,image_size);
 if(ok) ok=address_space_protect_page(space,kUserCodeAddress,vmm::kUser);
 if(!ok){(void)address_space_destroy(space);return 0U;}
 process.used=true; process.exited=false; process.expect_isolation_fault=expect_isolation_fault;
 process.isolation_fault_seen=false; process.process_id=next_process_id++;
 if(next_process_id==0U) next_process_id=1U;
 process.address_space=space; process.exit_code=-1;
 return encode(index,process.generation);
}
bool process_run(ProcessHandle handle) noexcept {
 uint32_t index=0U; ProcessSlot* process=nullptr;
 if(!decode(handle,&index,&process)||process->exited||current_slot>=0) return false;
 const uint64_t old_rsp0=tss_rsp0();
 if(old_rsp0==0U||!address_space_activate(process->address_space)) return false;
 current_slot=static_cast<int32_t>(index); process->exit_code=-1;
 const uint64_t result=sosos_enter_user(kUserCodeAddress,kUserStackTop-16U);
 (void)address_space_activate_kernel(); (void)tss_set_rsp0(old_rsp0);
 current_slot=-1;
 if(result!=static_cast<uint64_t>(process->exit_code)) return false;
 process->exited=true;
 return process->exit_code==0&&
        (!process->expect_isolation_fault||process->isolation_fault_seen);
}
bool process_destroy(ProcessHandle handle) noexcept {
 uint32_t index=0U; ProcessSlot* process=nullptr;
 if(!decode(handle,&index,&process)||current_slot==static_cast<int32_t>(index)) return false;
 if(!address_space_destroy(process->address_space)) return false;
 process->used=false; process->address_space=0U; ++process->generation;
 if(process->generation==0U) process->generation=1U;
 return true;
}
uint32_t process_id(ProcessHandle handle) noexcept {
 uint32_t index=0U; ProcessSlot* process=nullptr;
 return decode(handle,&index,&process)?process->process_id:0U;
}
AddressSpaceHandle process_address_space(ProcessHandle handle) noexcept {
 uint32_t index=0U; ProcessSlot* process=nullptr;
 return decode(handle,&index,&process)?process->address_space:0U;
}
bool process_write_memory(ProcessHandle handle,uint64_t destination,
                          const void* source,uint64_t length) noexcept {
 const AddressSpaceHandle space=process_address_space(handle);
 return space!=0U&&address_space_copy_to_user(space,destination,source,length);
}
bool process_read_memory(ProcessHandle handle,void* destination,
                         uint64_t source,uint64_t length) noexcept {
 const AddressSpaceHandle space=process_address_space(handle);
 return space!=0U&&address_space_copy_from_user(space,destination,source,length);
}
bool process_isolation_fault_seen(ProcessHandle handle) noexcept {
 uint32_t index=0U; ProcessSlot* process=nullptr;
 return decode(handle,&index,&process)&&process->isolation_fault_seen;
}
uint32_t process_current_id() noexcept {
 return current_slot<0?0U:processes[static_cast<uint32_t>(current_slot)].process_id;
}
AddressSpaceHandle process_current_address_space() noexcept {
 return current_slot<0?0U:processes[static_cast<uint32_t>(current_slot)].address_space;
}
bool process_copy_from_user(void* destination,uint64_t source,uint64_t length) noexcept {
 const AddressSpaceHandle space=process_current_address_space();
 return space!=0U&&address_space_copy_from_user(space,destination,source,length);
}
bool process_copy_to_user(uint64_t destination,const void* source,uint64_t length) noexcept {
 const AddressSpaceHandle space=process_current_address_space();
 return space!=0U&&address_space_copy_to_user(space,destination,source,length);
}
void process_request_exit(InterruptFrame* frame,int64_t code) noexcept {
 if(frame==nullptr||current_slot<0) return;
 ProcessSlot& process=processes[static_cast<uint32_t>(current_slot)];
 process.exit_code=code; frame->rip=reinterpret_cast<uint64_t>(&sosos_user_exit_stub);
 frame->cs=kKernelCodeSelector; frame->ss=kKernelDataSelector; frame->rsp=tss_rsp0();\n frame->rflags=0x202U; frame->rax=static_cast<uint64_t>(code);
}
bool process_handle_user_fault(uint64_t address,uint64_t error_code,
                               uint64_t* saved_instruction_pointer) noexcept {
 if(current_slot<0||saved_instruction_pointer==nullptr) return false;
 ProcessSlot& process=processes[static_cast<uint32_t>(current_slot)];
 if(!process.expect_isolation_fault||process.isolation_fault_seen||
    address!=kUserSecretAddress||(error_code&0x7ULL)!=0x4ULL) return false;
 *saved_instruction_pointer+=3ULL; process.isolation_fault_seen=true; return true;
}
uint64_t process_current_exit_code() noexcept {
 return current_slot<0?static_cast<uint64_t>(-1LL):
        static_cast<uint64_t>(processes[static_cast<uint32_t>(current_slot)].exit_code);
}
}

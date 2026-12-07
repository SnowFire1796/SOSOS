#include "sosos/process.hpp"
#include "sosos/ipc.hpp"
#include "sosos/kernel.hpp"
#include "sosos/tss.hpp"
#include "sosos/user_abi.hpp"
#include "sosos/sos_image.hpp"
#include "sosos/vmm_paging.hpp"
#include "sosos/process_list.hpp"

namespace sosos {
namespace {
struct InterruptGuard {
 bool restore;
 InterruptGuard() noexcept { uint64_t f; __asm__ volatile("pushfq; popq %0; cli":"=r"(f)::"memory"); restore=(f&(1ULL<<9U))!=0U; }
 ~InterruptGuard() noexcept { if(restore)__asm__ volatile("sti":::"memory"); }
};
[[noreturn]] void process_fatal_context_restore() noexcept {
 serial_write("SOSOS: FATAL: failed to restore parent address space after ProcessSpawn\n");
 for(;;)__asm__ volatile("cli; hlt":::"memory");
}
constexpr uint32_t kNoCurrentProcess=UINT32_MAX;
struct ProcessSlot {
 bool used; bool exited; bool expect_isolation_fault; bool isolation_fault_seen; bool thread_finished; bool ipc_timed_out; bool ipc_cancelled; bool storage_access; bool input_access; bool display_access; bool cleanup_pending; bool session_suspended; bool session_control; bool launch_suspended; bool orphaned; ProcessIdentity identity;
 uint32_t generation; uint32_t process_id; AddressSpaceHandle address_space; int64_t exit_code;
 uint64_t thread_handle;
 uint64_t entry_point;
 uint64_t user_stack_pointer;
 uint32_t parent_pid;
 uint32_t waiters[4];
};
ProcessSlot* processes=nullptr;
uint32_t process_capacity=0U;
uint32_t current_slot=kNoCurrentProcess;
uint32_t supervisor_pid=0U;
uint32_t next_process_id=1U;
bool ensure_process_capacity(uint32_t required) noexcept {
 if(required<=process_capacity)return true;
 uint32_t next_capacity=process_capacity==0U?4U:process_capacity;
 while(next_capacity<required){
  if(next_capacity>UINT32_MAX/2U){next_capacity=required;break;}
  next_capacity*=2U;
 }
 if(next_capacity>UINT32_MAX/sizeof(ProcessSlot))return false;
 auto* next=static_cast<ProcessSlot*>(
  pmm_heap_allocate(static_cast<uint64_t>(next_capacity)*sizeof(ProcessSlot)));
 if(next==nullptr)return false;
 for(uint32_t i=0U;i<next_capacity;++i)
  next[i]=i<process_capacity?processes[i]:ProcessSlot{};
 if(processes!=nullptr&&!pmm_heap_release(processes)){
  (void)pmm_heap_release(next);return false;
 }
 processes=next;process_capacity=next_capacity;return true;
}
bool decode(ProcessHandle handle,uint32_t* index,ProcessSlot** process) noexcept {
 const uint32_t encoded=static_cast<uint32_t>(handle);
 const uint32_t generation=static_cast<uint32_t>(handle>>32U);
 if(handle==0U||encoded==0U||encoded>process_capacity||generation==0U||
    index==nullptr||process==nullptr||processes==nullptr) return false;
 const uint32_t i=encoded-1U;
 if(!processes[i].used||processes[i].generation!=generation) return false;
 *index=i; *process=&processes[i]; return true;
}
ProcessHandle encode(uint32_t index,uint32_t generation) noexcept {
 return (static_cast<uint64_t>(generation)<<32U)|(static_cast<uint64_t>(index)+1ULL);
}
void retry_pending_process_cleanup() noexcept {
 if(processes==nullptr)return;
 bool progress=false;
 do{
  progress=false;
  for(uint32_t i=0U;i<process_capacity;++i)
   if(processes[i].used&&processes[i].cleanup_pending&&processes[i].parent_pid==0U&&i!=current_slot)
    if(process_destroy(encode(i,processes[i].generation)))progress=true;
 }while(progress);
}
void orphan_children_on_exit(uint32_t parent_pid) noexcept {
 if(parent_pid==0U||processes==nullptr)return;
 for(uint32_t i=0U;i<process_capacity;++i){
  ProcessSlot& child=processes[i];
  if(!child.used||child.parent_pid!=parent_pid)continue;
  child.parent_pid=0U;child.orphaned=true;
  if(child.exited&&child.thread_finished){
   child.cleanup_pending=true;
   continue;
  }
  if(!child.launch_suspended&&!child.session_suspended)continue;
  if(child.thread_handle!=0U&&!thread_terminate(child.thread_handle))continue;
  ipc::process_cleanup(child.process_id);
  child.exit_code=-1;child.exited=true;child.thread_finished=true;
  child.launch_suspended=false;child.session_suspended=false;
  child.cleanup_pending=true;
 }
}
uint32_t allocate_process_id() noexcept {
 for(uint32_t attempt=0U;attempt<=process_capacity;++attempt){
  const uint32_t candidate=next_process_id++;
  if(next_process_id==0U)next_process_id=1U;
  if(candidate==0U)continue;
  bool in_use=false;
  for(uint32_t i=0U;i<process_capacity;++i)
   if(processes[i].used&&processes[i].process_id==candidate){in_use=true;break;}
  if(!in_use)return candidate;
 }
 return 0U;
}
void process_task_finish(ProcessSlot& process) noexcept {
 // Termination, the process-visible finished flag, and parent wakeups must be
 // one non-preemptible transition. Otherwise the scheduler can reap this
 // task's stack after thread_terminate() but before thread_finished is set.
 InterruptGuard guard;
 orphan_children_on_exit(process.process_id);
 (void)address_space_shared_cleanup_process(process.process_id);
 if(process.thread_handle!=0U)(void)thread_terminate(process.thread_handle);
 process.thread_finished=true;
 if(process.orphaned&&process.parent_pid==0U)
  process.cleanup_pending=true;
 for(uint32_t i=0U;i<4U;++i){
  const uint32_t waiter=process.waiters[i];
  process.waiters[i]=0U;
  if(waiter!=0U)(void)process_wake_by_id(waiter);
 }
 retry_pending_process_cleanup();
}
void process_task_entry(uint64_t raw) noexcept {
 const ProcessHandle handle=raw;
 if(!scheduler_bind_current_process(handle)){
  InterruptGuard guard;
  uint32_t failed_index=0U;ProcessSlot* failed=nullptr;
  if(decode(handle,&failed_index,&failed)){
   failed->exit_code=-1;failed->exited=true;ipc::process_cleanup(failed->process_id);
   process_task_finish(*failed);
  }
  return;
 }
 (void)process_run(handle);
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(!decode(handle,&index,&process))return;
 if(!process->exited){
  process->exit_code=-1;process->exited=true;
  ipc::process_cleanup(process->process_id);
 }
 process_task_finish(*process);
}

constexpr uint64_t kSosTextBase=64ULL * 1024ULL * 1024ULL * 1024ULL;
constexpr uint64_t kSosRodataBase=kSosTextBase+16ULL*1024ULL*1024ULL;
constexpr uint64_t kSosDataBase=kSosTextBase+32ULL*1024ULL*1024ULL;
constexpr uint64_t kSosStackTop=65ULL * 1024ULL * 1024ULL * 1024ULL;
constexpr uint32_t kSosMaxArguments=8U;
constexpr uint32_t kSosMaxStringBytes=128U;

bool map_user_region(AddressSpaceHandle space,uint64_t base,uint64_t bytes,
                     uint64_t permissions,uint32_t maximum_pages) noexcept {
 if(bytes==0U)return true;
 const uint64_t page_size=vmm::kPageSize;
 if(bytes>static_cast<uint64_t>(maximum_pages)*page_size)return false;
 const uint64_t pages=(bytes+page_size-1U)/page_size;
 for(uint64_t i=0U;i<pages;++i)
  if(!address_space_allocate_page(space,base+i*page_size,permissions))return false;
 return true;
}
bool protect_user_region(AddressSpaceHandle space,uint64_t base,uint64_t bytes,
                         uint64_t permissions) noexcept {
 if(bytes==0U)return true;
 const uint64_t pages=(bytes+vmm::kPageSize-1U)/vmm::kPageSize;
 for(uint64_t i=0U;i<pages;++i)
  if(!address_space_protect_page(space,base+i*vmm::kPageSize,permissions))return false;
 return true;
}
bool copy_image_region(AddressSpaceHandle space,uint64_t destination,
                       const uint8_t* image,uint32_t offset,uint32_t size) noexcept {
 return size==0U||address_space_copy_to_user(space,destination,image+offset,size);
}
bool build_initial_user_stack(AddressSpaceHandle space,uint16_t stack_pages,
                              const char* const* argv,uint32_t argc,
                              const char* const* envp,uint32_t envc,
                              uint64_t* stack_pointer) noexcept {
 if(stack_pointer==nullptr||argc>kSosMaxArguments||envc>kSosMaxArguments||
    (argc!=0U&&argv==nullptr)||(envc!=0U&&envp==nullptr))return false;
 const uint64_t stack_base=kSosStackTop-static_cast<uint64_t>(stack_pages)*vmm::kPageSize;
 uint64_t cursor=kSosStackTop;
 uint64_t argv_addresses[kSosMaxArguments];
 uint64_t env_addresses[kSosMaxArguments];
 auto place_string=[&](const char* value,uint64_t* address) noexcept {
  if(value==nullptr||address==nullptr)return false;
  uint32_t length=0U;
  while(length<kSosMaxStringBytes&&value[length]!='\0')++length;
  if(length==kSosMaxStringBytes)return false;
  ++length;
  if(cursor<stack_base+length)return false;
  cursor-=length;
  if(!address_space_copy_to_user(space,cursor,value,length))return false;
  *address=cursor;
  return true;
 };
 for(uint32_t i=0U;i<argc;++i)if(!place_string(argv[i],&argv_addresses[i]))return false;
 for(uint32_t i=0U;i<envc;++i)if(!place_string(envp[i],&env_addresses[i]))return false;
 cursor&=~7ULL;
 uint64_t words[23U];
 uint32_t count=0U;
 words[count++]=argc;
 for(uint32_t i=0U;i<argc;++i)words[count++]=argv_addresses[i];
 words[count++]=0U;
 for(uint32_t i=0U;i<envc;++i)words[count++]=env_addresses[i];
 words[count++]=0U;
 // Minimal auxiliary vector: AT_PAGESZ followed by AT_NULL.
 words[count++]=6U; words[count++]=vmm::kPageSize;
 words[count++]=0U; words[count++]=0U;
 const uint64_t metadata_bytes=static_cast<uint64_t>(count)*sizeof(uint64_t);
 if(cursor<stack_base+metadata_bytes)return false;
 const uint64_t initial_rsp=(cursor-metadata_bytes)&~15ULL;
 if(initial_rsp<stack_base)return false;
 if(!address_space_copy_to_user(space,initial_rsp,words,metadata_bytes))return false;
 *stack_pointer=initial_rsp;
 return true;
}
bool valid_launch_strings(const char* const* values,uint32_t count) noexcept {
 if(count>kSosMaxArguments||(count!=0U&&values==nullptr))return false;
 for(uint32_t i=0U;i<count;++i){
  if(values[i]==nullptr)return false;
  uint32_t length=0U;
  while(length<kSosMaxStringBytes&&values[i][length]!='\0')++length;
  if(length==kSosMaxStringBytes)return false;
 }
 return true;
}
}
ProcessHandle process_create(const uint8_t* image,uint64_t image_size,
                             bool map_private_secret,bool expect_isolation_fault) noexcept {
 InterruptGuard guard;
 retry_pending_process_cleanup();
 if(image==nullptr||image_size==0U||image_size>vmm::kPageSize){serial_write("SOSOS: ERROR: process_create invalid image\n");return 0U;}
 if(!ensure_process_capacity(process_capacity==0U?4U:process_capacity))return 0U;
 uint32_t index=0U;
 while(index<process_capacity&&processes[index].used)++index;
 if(index==process_capacity){
  if(process_capacity==UINT32_MAX||!ensure_process_capacity(process_capacity+1U))return 0U;
 }
 ProcessSlot& process=processes[index];
 if(process.generation==0U) process.generation=1U;
 const AddressSpaceHandle space=address_space_create();
 if(space==0U){serial_write("SOSOS: ERROR: address-space table/allocation failed\n");return 0U;}
 const uint64_t rw_user_nx=vmm::kUser|vmm::kWritable|vmm::kNoExecute;
 bool ok=address_space_allocate_page(space,kUserCodeAddress,rw_user_nx)&&
         address_space_allocate_page(space,kUserDataAddress,rw_user_nx)&&
         address_space_allocate_page(space,kUserStackAddress,rw_user_nx);
 if(ok&&map_private_secret) ok=address_space_allocate_page(space,kUserSecretAddress,rw_user_nx);
 if(ok) ok=address_space_copy_to_user(space,kUserCodeAddress,image,image_size);
 if(ok) ok=address_space_protect_page(space,kUserCodeAddress,vmm::kUser);
 if(!ok){
  serial_write("SOSOS: ERROR: process address-space mapping failed\n");
  if(!address_space_destroy(space))(void)address_space_destroy(space);
  return 0U;
 }
 const uint32_t new_process_id=allocate_process_id();
 if(new_process_id==0U){
  if(!address_space_destroy(space))(void)address_space_destroy(space);
  return 0U;
 }
 if(!address_space_mark_process_owned(space)){
  if(!address_space_destroy(space))(void)address_space_destroy(space);
  return 0U;
 }
 process.used=true; process.exited=false; process.expect_isolation_fault=expect_isolation_fault;
 process.isolation_fault_seen=false; process.process_id=new_process_id;
 process.address_space=space; process.exit_code=-1; process.thread_handle=0U;process.entry_point=kUserCodeAddress;process.user_stack_pointer=kUserStackAddress+vmm::kPageSize-16U;process.thread_finished=false;process.ipc_timed_out=false;process.ipc_cancelled=false;process.storage_access=false;process.input_access=false;process.display_access=false;process.cleanup_pending=false;process.session_suspended=false;process.session_control=false;process.launch_suspended=false;process.orphaned=false;process.identity={0U,0U,0U,0U,{0U,0U,0U}};
 process.parent_pid=0U;for(uint32_t i=0U;i<4U;++i)process.waiters[i]=0U;
 return encode(index,process.generation);
}
bool process_run(ProcessHandle handle) noexcept {
 uint32_t index=0U,generation=0U;AddressSpaceHandle space=0U;
 uint64_t entry_point=0U,user_stack_pointer=0U;
 {
  InterruptGuard guard;
  ProcessSlot* process=nullptr;
  if(!decode(handle,&index,&process)||process->exited)return false;
  generation=process->generation;space=process->address_space;
  entry_point=process->entry_point;user_stack_pointer=process->user_stack_pointer;
  process->exit_code=-1;
 }
 const uint64_t old_rsp0=tss_rsp0();
 if(old_rsp0==0U||!address_space_activate(space)) return false;
 {
  InterruptGuard guard;
  if(index>=process_capacity||!processes[index].used||
     processes[index].generation!=generation)return false;
  current_slot=index;
 }
 const uint64_t result=sosos_enter_user(entry_point,user_stack_pointer);
 (void)address_space_activate_kernel();
 uint64_t flags;__asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
 if(index>=process_capacity||!processes[index].used||
    processes[index].generation!=generation){
  (void)tss_set_rsp0(old_rsp0);
  (void)scheduler_set_current_user_rsp0(old_rsp0);
  if((flags&(1ULL<<9U))!=0U)__asm__ volatile("sti":::"memory");
  return false;
 }
 ProcessSlot& current=processes[index];
 (void)tss_set_rsp0(old_rsp0);(void)scheduler_set_current_user_rsp0(old_rsp0);
 current_slot=kNoCurrentProcess;
 const bool restore=(flags&(1ULL<<9U))!=0U;
 if(result!=static_cast<uint64_t>(current.exit_code)){
  if(restore)__asm__ volatile("sti":::"memory");
  return false;
 }
 const uint32_t finished_pid=current.process_id;
 const int64_t exit_code=current.exit_code;
 const bool isolation_ok=!current.expect_isolation_fault||current.isolation_fault_seen;
 ipc::process_cleanup(finished_pid);
 current.exited=true;
 if(restore)__asm__ volatile("sti":::"memory");
 return exit_code==0&&isolation_ok;
}

ProcessHandle process_create_sos(const uint8_t* image,uint64_t image_size,
                                 const char* const* argv,uint32_t argc,
                                 const char* const* envp,uint32_t envc) noexcept {
 InterruptGuard guard;
 retry_pending_process_cleanup();
 sos_image::Header header{};
 if(!sos_image::validate(image,image_size,&header)||
    !valid_launch_strings(argv,argc)||!valid_launch_strings(envp,envc)){
  serial_write("SOSOS: ERROR: ProcessSpawnSos image or argv validation failed\n");return 0U;
 }
 if(!ensure_process_capacity(process_capacity==0U?4U:process_capacity)){
  serial_write("SOSOS: ERROR: ProcessSpawnSos process table growth failed\n");return 0U;
 }
 uint32_t index=0U;
 while(index<process_capacity&&processes[index].used)++index;
 if(index==process_capacity){
  if(process_capacity==UINT32_MAX||!ensure_process_capacity(process_capacity+1U))return 0U;
 }
 ProcessSlot& process=processes[index];
 if(process.generation==0U)process.generation=1U;
 const AddressSpaceHandle space=address_space_create();
 if(space==0U){serial_write("SOSOS: ERROR: ProcessSpawnSos address-space allocation failed\n");return 0U;}
 constexpr uint64_t rw_user_nx=vmm::kUser|vmm::kWritable|vmm::kNoExecute;
 constexpr uint64_t ro_user_nx=vmm::kUser|vmm::kNoExecute;
 const uint64_t data_bytes=static_cast<uint64_t>(header.data_size)+header.bss_size;
 const uint64_t stack_bytes=static_cast<uint64_t>(header.stack_pages)*vmm::kPageSize;
 bool ok=map_user_region(space,kSosTextBase,header.text_size,rw_user_nx,16U)&&
         map_user_region(space,kSosRodataBase,header.rodata_size,rw_user_nx,32U)&&
         map_user_region(space,kSosDataBase,data_bytes,rw_user_nx,16U)&&
         map_user_region(space,kSosStackTop-stack_bytes,stack_bytes,rw_user_nx,12U);
 if(ok)ok=copy_image_region(space,kSosTextBase,image,header.text_offset,header.text_size)&&
          copy_image_region(space,kSosRodataBase,image,header.rodata_offset,header.rodata_size)&&
          copy_image_region(space,kSosDataBase,image,header.data_offset,header.data_size);
 if(ok)ok=protect_user_region(space,kSosTextBase,header.text_size,vmm::kUser)&&
          protect_user_region(space,kSosRodataBase,header.rodata_size,ro_user_nx);
 uint64_t initial_rsp=0U;
 if(ok)ok=build_initial_user_stack(space,header.stack_pages,argv,argc,envp,envc,&initial_rsp);
 if(!ok){
  serial_write("SOSOS: ERROR: ProcessSpawnSos user mapping/image/stack setup failed\n");
  if(!address_space_destroy(space))(void)address_space_destroy(space);
  return 0U;
 }
 const uint32_t new_process_id=allocate_process_id();
 if(new_process_id==0U){
  serial_write("SOSOS: ERROR: ProcessSpawnSos PID allocation failed\n");
  if(!address_space_destroy(space))(void)address_space_destroy(space);
  return 0U;
 }
 if(!address_space_mark_process_owned(space)){
  serial_write("SOSOS: ERROR: ProcessSpawnSos address-space ownership failed\n");
  if(!address_space_destroy(space))(void)address_space_destroy(space);
  return 0U;
 }
 process.used=true;process.exited=false;process.expect_isolation_fault=false;
 process.isolation_fault_seen=false;process.process_id=new_process_id;
 process.address_space=space;process.exit_code=-1;process.thread_handle=0U;
 process.entry_point=kSosTextBase+header.entry_offset;
 process.user_stack_pointer=initial_rsp;process.thread_finished=false;
 process.ipc_timed_out=false;process.ipc_cancelled=false;process.storage_access=false;process.input_access=false;process.display_access=false;process.cleanup_pending=false;process.session_suspended=false;process.launch_suspended=false;process.orphaned=false;process.identity={0U,0U,0U,0U,{0U,0U,0U}};process.parent_pid=0U;
 for(uint32_t i=0U;i<4U;++i)process.waiters[i]=0U;
 return encode(index,process.generation);
}
bool process_destroy(ProcessHandle handle) noexcept {
 InterruptGuard guard;
 uint32_t index=0U; ProcessSlot* process=nullptr;
 if(!decode(handle,&index,&process)||current_slot==index) return false;
 if(process->thread_handle!=0U&&!process->thread_finished)return false;
 ipc::process_cleanup(process->process_id);
 for(uint32_t p=0U;p<process_capacity;++p)
  for(uint32_t w=0U;w<4U;++w)
   if(processes[p].waiters[w]==process->process_id)processes[p].waiters[w]=0U;
 process->cleanup_pending=true;
 if(!address_space_shared_cleanup_process(process->process_id))return false;
 if(!address_space_destroy(process->address_space)) return false;
 // A child must never retain authority to a parent PID after that parent is
 // destroyed. Orphans become kernel-owned and can only be reaped by the kernel.
 for(uint32_t child=0U;child<process_capacity;++child){
  ProcessSlot& orphan=processes[child];
  if(!orphan.used||orphan.parent_pid!=process->process_id)continue;
  orphan.parent_pid=0U;orphan.orphaned=true;
  if(orphan.exited&&orphan.thread_finished)orphan.cleanup_pending=true;
  else if(orphan.launch_suspended||orphan.session_suspended){
   if(orphan.thread_handle==0U||thread_terminate(orphan.thread_handle)){
    ipc::process_cleanup(orphan.process_id);
    orphan.exit_code=-1;orphan.exited=true;orphan.thread_finished=true;
    orphan.launch_suspended=false;orphan.session_suspended=false;
    orphan.cleanup_pending=true;
   }
  }
 }
 if(process->process_id==supervisor_pid)supervisor_pid=0U;
 process->used=false; process->cleanup_pending=false; process->display_access=false; process->launch_suspended=false; process->orphaned=false; process->address_space=0U; process->thread_handle=0U; ++process->generation;
 if(process->generation==0U) process->generation=1U;
 return true;
}
ProcessHandle process_spawn(const uint8_t* image,uint64_t image_size,bool secret,bool expect_fault) noexcept {
 InterruptGuard guard;
 const uint32_t parent_pid=process_current_id();
 const ProcessHandle parent_handle=(current_slot!=kNoCurrentProcess&&
     current_slot<process_capacity)
     ?encode(current_slot,processes[current_slot].generation):0U;
 const ProcessHandle handle=process_create(image,image_size,secret,expect_fault);
 if(handle==0U){serial_write("SOSOS: ERROR: process_spawn create failed parent=");serial_write_hex(parent_pid);serial_write("\n");return 0U;}
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(!decode(handle,&index,&process))return 0U;
 // Kernel stacks must be mapped in the canonical kernel root, not only in
 // the currently running parent's private CR3.
 if(parent_handle!=0U&&!address_space_activate_kernel()){
  serial_write("SOSOS: ERROR: ProcessSpawnSos kernel address-space activation failed\\n");
  (void)process_destroy(handle);return 0U;
 }
 const uint64_t thread=thread_create_context(process_task_entry,handle);
 if(thread==0U){
  serial_write("SOSOS: ERROR: ProcessSpawnSos thread/stack allocation failed\\n");
  serial_write("SOSOS: ERROR: process_spawn thread allocation failed\n");
  if(parent_handle!=0U&&!process_context_switch(parent_handle))process_fatal_context_restore();
  (void)process_destroy(handle);return 0U;
 }
 process->parent_pid=parent_pid;
 if(parent_pid!=0U){
  for(uint32_t p=0U;p<process_capacity;++p)if(processes[p].used&&processes[p].process_id==parent_pid){process->identity=(parent_pid==supervisor_pid)?ProcessIdentity{65534U,65534U,kIdentityPermissionReadFiles|kIdentityPermissionLaunchApps,3U,{0U,0U,0U}}:processes[p].identity;break;}
 }
 process->thread_handle=thread;
 if(!address_space_sync_kernel_mappings(process->address_space)){
  serial_write("SOSOS: ERROR: process_spawn kernel-map sync failed\n");
  (void)thread_terminate(thread);process->thread_finished=true;
  if(parent_handle!=0U&&!process_context_switch(parent_handle))process_fatal_context_restore();
  if(!process_destroy(handle))process->parent_pid=0U;
  return 0U;
 }
 if(parent_handle!=0U&&!process_context_switch(parent_handle))process_fatal_context_restore();
 return handle;
}

ProcessHandle process_spawn_sos(const uint8_t* image,uint64_t image_size,
                                const char* const* argv,uint32_t argc,
                                const char* const* envp,uint32_t envc,
                                bool start_suspended) noexcept {
 InterruptGuard guard;
 const uint32_t parent_pid=process_current_id();
 const ProcessHandle parent_handle=(current_slot!=kNoCurrentProcess&&
     current_slot<process_capacity)
     ?encode(current_slot,processes[current_slot].generation):0U;
 const ProcessHandle handle=process_create_sos(image,image_size,argv,argc,envp,envc);
 if(handle==0U){serial_write("SOSOS: ERROR: ProcessSpawnSos process image construction failed\\n");return 0U;}
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(!decode(handle,&index,&process))return 0U;
 if(parent_handle!=0U&&!address_space_activate_kernel()){
  (void)process_destroy(handle);return 0U;
 }
 const uint64_t thread=thread_create_context(process_task_entry,handle);
 if(thread==0U){
  if(parent_handle!=0U&&!process_context_switch(parent_handle))process_fatal_context_restore();
  (void)process_destroy(handle);return 0U;
 }
 process->parent_pid=parent_pid;
 if(parent_pid!=0U){
  for(uint32_t p=0U;p<process_capacity;++p)if(processes[p].used&&processes[p].process_id==parent_pid){process->identity=(parent_pid==supervisor_pid)?ProcessIdentity{65534U,65534U,kIdentityPermissionReadFiles|kIdentityPermissionLaunchApps,3U,{0U,0U,0U}}:processes[p].identity;break;}
 }
 process->thread_handle=thread;
 process->launch_suspended=start_suspended;
 if(start_suspended&&!thread_suspend(thread)){
  serial_write("SOSOS: ERROR: ProcessSpawnSos launch suspension failed\\n");
  (void)thread_terminate(thread);process->thread_finished=true;
  if(parent_handle!=0U&&!process_context_switch(parent_handle))process_fatal_context_restore();
  if(!process_destroy(handle))process->parent_pid=0U;
  return 0U;
 }
 if(!address_space_sync_kernel_mappings(process->address_space)){
  serial_write("SOSOS: ERROR: ProcessSpawnSos kernel mapping synchronization failed\\n");
  (void)thread_terminate(thread);process->thread_finished=true;
  if(parent_handle!=0U&&!process_context_switch(parent_handle))process_fatal_context_restore();
  if(!process_destroy(handle))process->parent_pid=0U;
  return 0U;
 }
 if(parent_handle!=0U&&!process_context_switch(parent_handle))process_fatal_context_restore();
 return handle;
}
ProcessHandle process_spawn_supervisor_sos(const uint8_t* image,uint64_t image_size,
                                           const char* const* argv,uint32_t argc,
                                           const char* const* envp,uint32_t envc) noexcept {
 InterruptGuard guard;
 if(supervisor_pid!=0U)return 0U;
 const ProcessHandle handle=process_spawn_sos(image,image_size,argv,argc,envp,envc);
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(handle==0U||!decode(handle,&index,&process)||process->parent_pid!=0U||process->exited)
  return 0U;
 supervisor_pid=process->process_id;
 process->identity={0U,0U,kIdentityKnownPermissions,1U,{0U,0U,0U}};
 return handle;
}
bool process_reap(ProcessHandle handle,uint32_t caller_pid,int64_t* code) noexcept {
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(code==nullptr||!decode(handle,&index,&process)||!process->exited||
    process->parent_pid!=caller_pid)return false;
 if(process->thread_handle!=0U&&!process->thread_finished)return false;
 *code=process->exit_code;
 if(process_destroy(handle))return true;
 // Reap is a one-shot request. If another process still pins this process's
 // shared memory, transfer it to the kernel reaper rather than requiring the
 // parent to guess when a later retry is safe.
 if(decode(handle,&index,&process)&&process->cleanup_pending){
  process->parent_pid=0U;
  return true;
 }
 return false;
}
void process_retry_pending_cleanup() noexcept {
 InterruptGuard guard;
 retry_pending_process_cleanup();
}
InterruptFrame* process_wait_dispatch(ProcessHandle handle,InterruptFrame* frame) noexcept {
 if(frame==nullptr)return frame;
 bool should_block=false;
 {
  InterruptGuard guard;
  const uint32_t caller=(current_slot==kNoCurrentProcess||current_slot>=process_capacity)?0U:processes[current_slot].process_id;
  uint32_t index=0U;ProcessSlot* process=nullptr;
  if(caller==0U||!decode(handle,&index,&process)||process->parent_pid!=caller){
   frame->rax=static_cast<uint64_t>(-2LL);return frame;
  }
  if(process->exited&&process->thread_finished){
   frame->rax=static_cast<uint64_t>(process->exit_code);return frame;
  }
  for(uint32_t i=0U;i<4U;++i)if(process->waiters[i]==caller){should_block=true;break;}
  if(!should_block){
   for(uint32_t i=0U;i<4U;++i)if(process->waiters[i]==0U){
    process->waiters[i]=caller;should_block=true;break;
   }
  }
  if(!should_block){frame->rax=static_cast<uint64_t>(-3LL);return frame;}
 }
 return scheduler_block_current(frame);
}
bool process_is_exited(ProcessHandle handle) noexcept {
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 return decode(handle,&index,&process)&&process->exited;
}
bool process_exit_code(ProcessHandle handle,int64_t* code) noexcept {
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(code==nullptr||!decode(handle,&index,&process)||!process->exited)return false;
 *code=process->exit_code;return true;
}
bool process_wake_by_id(uint32_t pid) noexcept {
 if(pid==0U)return false;InterruptGuard guard;
 for(uint32_t i=0U;i<process_capacity;++i){
  ProcessSlot& p=processes[i];
  if(p.used&&p.process_id==pid&&p.thread_handle!=0U)return thread_wake(p.thread_handle);
 }
 return false;
}
bool process_context_switch(ProcessHandle handle) noexcept {
 InterruptGuard guard;
 if(handle==0U){current_slot=kNoCurrentProcess;return address_space_kernel_root()==0U||address_space_activate_kernel();}
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(!decode(handle,&index,&process))return false;
 if(process->exited){current_slot=kNoCurrentProcess;return address_space_activate_kernel();}
 if(!address_space_sync_kernel_mappings(process->address_space)||
    !address_space_activate(process->address_space))return false;
 current_slot=index;return true;
}
uint32_t process_id(ProcessHandle handle) noexcept {
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 return decode(handle,&index,&process)?process->process_id:0U;
}
bool process_is_child(ProcessHandle handle,uint32_t parent_pid) noexcept {
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 return parent_pid!=0U&&decode(handle,&index,&process)&&process->parent_pid==parent_pid;
}
bool process_resume(ProcessHandle handle,uint32_t parent_pid) noexcept {
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(parent_pid==0U||!decode(handle,&index,&process)||process->parent_pid!=parent_pid||
    process->exited||!process->launch_suspended||process->thread_handle==0U)return false;
 if(!thread_resume(process->thread_handle))return false;
 process->launch_suspended=false;
 return true;
}
bool process_terminate_child(ProcessHandle handle,uint32_t parent_pid,int64_t exit_code) noexcept {
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(parent_pid==0U||!decode(handle,&index,&process)||process->parent_pid!=parent_pid||
    index==current_slot)return false;
 if(process->exited)return process->thread_finished;
 if(process->thread_handle!=0U&&!thread_terminate(process->thread_handle))return false;
 process->exit_code=exit_code;process->exited=true;
 ipc::process_cleanup(process->process_id);
 process_task_finish(*process);
 return true;
}
bool process_list_children(uint32_t parent_pid,uint32_t* output,uint32_t capacity,
                           uint32_t* copied,uint32_t* total) noexcept {
 InterruptGuard guard;
 return process_detail::collect_children(
  process_capacity,parent_pid,output,capacity,copied,total,
  [](uint32_t index,uint32_t parent) noexcept {
   return processes[index].used&&processes[index].parent_pid==parent;
  },
  [](uint32_t index) noexcept {return processes[index].process_id;});
}
bool process_grant_storage(ProcessHandle handle,uint32_t caller_pid) noexcept {
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(caller_pid==0U||caller_pid!=supervisor_pid||!decode(handle,&index,&process)||
    process->exited||process->parent_pid!=caller_pid)return false;
 process->storage_access=true;return true;
}
bool process_has_storage_access(uint32_t process_id_value) noexcept {
 if(process_id_value==0U)return false;InterruptGuard guard;
 for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&!processes[i].exited&&processes[i].process_id==process_id_value)return processes[i].storage_access;
 return false;
}
bool process_grant_input(ProcessHandle handle,uint32_t caller_pid) noexcept {
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(caller_pid==0U||caller_pid!=supervisor_pid||!decode(handle,&index,&process)||process->exited||process->parent_pid!=caller_pid)return false;
 process->input_access=true;return true;
}
bool process_has_input_access(uint32_t process_id_value) noexcept {
 if(process_id_value==0U)return false;InterruptGuard guard;
 for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&!processes[i].exited&&processes[i].process_id==process_id_value)return processes[i].input_access;
 return false;
}
bool process_grant_display(ProcessHandle handle,uint32_t caller_pid) noexcept {
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(caller_pid==0U||caller_pid!=supervisor_pid||
    !decode(handle,&index,&process)||process->exited||process->parent_pid!=caller_pid)return false;
 process->display_access=true;return true;
}
bool process_set_identity(ProcessHandle handle,uint32_t caller_pid,const ProcessIdentity& identity) noexcept {
 InterruptGuard guard;
 uint32_t index=0U;ProcessSlot* process=nullptr;
 if(caller_pid==0U||caller_pid!=supervisor_pid||!decode(handle,&index,&process)||
    process->exited||process->parent_pid!=caller_pid||identity.user_id==0U||identity.group_id==0U||
    identity.role<1U||identity.role>kIdentityRoleSessionControl||
    (identity.role==kIdentityRoleSessionControl&&identity.permissions!=0U)||
    (identity.permissions&~kIdentityKnownPermissions)!=0U||
    identity.reserved[0]!=0U||identity.reserved[1]!=0U||identity.reserved[2]!=0U)return false;
 process->identity=identity;process->session_control=identity.role==kIdentityRoleSessionControl;return true;
}
bool process_set_identity_for_user(uint32_t user_id,uint32_t caller_pid,const ProcessIdentity& identity) noexcept {
 InterruptGuard guard;
 if(user_id==0U||caller_pid==0U||caller_pid!=supervisor_pid||identity.user_id==0U||
    identity.group_id==0U||identity.role<1U||identity.role>3U||
    (identity.permissions&~kIdentityKnownPermissions)!=0U||
    identity.reserved[0]!=0U||identity.reserved[1]!=0U||identity.reserved[2]!=0U)return false;
 const bool suspend=identity.permissions==0U;
 for(uint32_t i=0U;i<process_capacity;++i){
  ProcessSlot& p=processes[i];
  if(!p.used||p.exited||p.identity.user_id!=user_id||p.thread_handle==0U||p.thread_finished||p.session_control)continue;
  if(suspend&&!p.session_suspended){
   ThreadState state=ThreadState::Free;
   if(!thread_query(p.thread_handle,&state))return false;
   if(state==ThreadState::Terminated||state==ThreadState::Free)return false;
  }
  if(!suspend&&p.session_suspended){
   ThreadState state=ThreadState::Free;
   if(!thread_query(p.thread_handle,&state)||state!=ThreadState::Suspended)return false;
  }
 }
 if(suspend){
  for(uint32_t i=0U;i<process_capacity;++i){
   ProcessSlot& p=processes[i];
   if(!p.used||p.exited||p.identity.user_id!=user_id||p.thread_handle==0U||p.thread_finished||p.session_suspended||p.session_control)continue;
   ThreadState state=ThreadState::Free;
   if(!thread_query(p.thread_handle,&state))return false;
   if(state==ThreadState::Ready||state==ThreadState::Running||state==ThreadState::Blocked){
    if(!thread_suspend(p.thread_handle))return false;
    p.session_suspended=true;
   }
  }
 }else{
  for(uint32_t i=0U;i<process_capacity;++i){
   ProcessSlot& p=processes[i];
   if(p.used&&!p.exited&&p.identity.user_id==user_id&&p.session_suspended){
    if(!thread_resume(p.thread_handle))return false;
    p.session_suspended=false;
   }
  }
 }
 bool changed=false;
 for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&!processes[i].exited&&processes[i].identity.user_id==user_id){
   processes[i].identity=identity;changed=true;
  }
 return changed;
}
bool process_get_identity(uint32_t target_pid,uint32_t caller_pid,ProcessIdentity* identity) noexcept {
 if(target_pid==0U||caller_pid==0U||identity==nullptr)return false;
 InterruptGuard guard;
 if(caller_pid!=supervisor_pid&&caller_pid!=target_pid)return false;
 for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&!processes[i].exited&&processes[i].process_id==target_pid){*identity=processes[i].identity;return true;}
 return false;
}
bool process_has_identity_permission(uint32_t target_pid,uint32_t caller_pid,uint32_t permission) noexcept {
 if(target_pid==0U||caller_pid==0U||permission==0U||(permission&(permission-1U))!=0U||
    (permission&~kIdentityKnownPermissions)!=0U)return false;
 InterruptGuard guard;bool trusted_service=false;
 for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&!processes[i].exited&&processes[i].process_id==caller_pid)trusted_service=processes[i].storage_access;
 if(!trusted_service&&caller_pid!=supervisor_pid&&caller_pid!=target_pid)return false;
 for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&!processes[i].exited&&processes[i].process_id==target_pid)
   return (processes[i].identity.permissions&permission)!=0U;
 return false;
}
bool process_has_display_access(uint32_t process_id_value) noexcept {
 if(process_id_value==0U)return false;InterruptGuard guard;
 for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&!processes[i].exited&&processes[i].process_id==process_id_value)return processes[i].display_access;
 return false;
}
AddressSpaceHandle process_address_space(ProcessHandle handle) noexcept {
 InterruptGuard guard;
 uint32_t index=0U; ProcessSlot* process=nullptr;
 return decode(handle,&index,&process)?process->address_space:0U;
}
AddressSpaceHandle process_address_space_by_id(uint32_t pid) noexcept {
 if(pid==0U)return 0U;
 InterruptGuard guard;
 for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&processes[i].process_id==pid&&!processes[i].exited)
   return processes[i].address_space;
 return 0U;
}
bool process_is_child_pid(uint32_t parent_pid,uint32_t child_pid) noexcept {
 if(parent_pid==0U||child_pid==0U)return false;
 InterruptGuard guard;
 for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&processes[i].process_id==child_pid)
   return processes[i].parent_pid==parent_pid&&!processes[i].exited;
 return false;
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
 InterruptGuard guard;
 uint32_t index=0U; ProcessSlot* process=nullptr;
 return decode(handle,&index,&process)&&process->isolation_fault_seen;
}
bool process_exists(uint32_t pid) noexcept {
 if(pid==0U)return false;
 InterruptGuard guard;
 for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&!processes[i].exited&&processes[i].process_id==pid)return true;
 return false;
}
uint32_t process_current_id() noexcept {
 InterruptGuard guard;
 return current_slot==kNoCurrentProcess||current_slot>=process_capacity?0U:processes[current_slot].process_id;
}
AddressSpaceHandle process_current_address_space() noexcept {
 InterruptGuard guard;
 return current_slot==kNoCurrentProcess||current_slot>=process_capacity?0U:processes[current_slot].address_space;
}
bool process_copy_from_user(void* destination,uint64_t source,uint64_t length) noexcept {
 const AddressSpaceHandle space=process_current_address_space();
 return space!=0U&&address_space_copy_from_user(space,destination,source,length);
}
bool process_copy_to_user(uint64_t destination,const void* source,uint64_t length) noexcept {
 const AddressSpaceHandle space=process_current_address_space();
 return space!=0U&&address_space_copy_to_user(space,destination,source,length);
}
void process_mark_ipc_timeout(uint32_t pid) noexcept {
 InterruptGuard guard;for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&processes[i].process_id==pid)processes[i].ipc_timed_out=true;
}
void process_mark_ipc_cancelled(uint32_t pid) noexcept {
 InterruptGuard guard;for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&processes[i].process_id==pid)processes[i].ipc_cancelled=true;
}
bool process_take_ipc_timeout(uint32_t pid) noexcept {
 InterruptGuard guard;for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&processes[i].process_id==pid&&processes[i].ipc_timed_out){processes[i].ipc_timed_out=false;return true;}
 return false;
}
bool process_take_ipc_cancelled(uint32_t pid) noexcept {
 InterruptGuard guard;for(uint32_t i=0U;i<process_capacity;++i)
  if(processes[i].used&&processes[i].process_id==pid&&processes[i].ipc_cancelled){processes[i].ipc_cancelled=false;return true;}
 return false;
}
void process_request_exit(InterruptFrame* frame,int64_t code) noexcept {
 InterruptGuard guard;
 if(frame==nullptr||current_slot==kNoCurrentProcess||current_slot>=process_capacity)return;
 ProcessSlot& process=processes[current_slot];
 process.exit_code=code;frame->rip=reinterpret_cast<uint64_t>(&sosos_user_exit_stub);
 frame->cs=kKernelCodeSelector;frame->ss=kKernelDataSelector;frame->rsp=tss_rsp0();
 frame->rflags=0x202U;frame->rax=static_cast<uint64_t>(code);
}
bool process_handle_user_fault(uint64_t address,uint64_t error_code,
                               uint64_t* saved_instruction_pointer) noexcept {
 InterruptGuard guard;
 if(current_slot==kNoCurrentProcess||current_slot>=process_capacity||
    saved_instruction_pointer==nullptr)return false;
 ProcessSlot& process=processes[current_slot];
 if(process.expect_isolation_fault&&!process.isolation_fault_seen&&
    address==kUserSecretAddress&&(error_code&0x7ULL)==0x4ULL){
  *saved_instruction_pointer+=3ULL;process.isolation_fault_seen=true;return true;
 }
 if((saved_instruction_pointer[1]&3ULL)!=3ULL)return false;
 process.exit_code=-14;
 saved_instruction_pointer[-3]=static_cast<uint64_t>(process.exit_code);
 saved_instruction_pointer[0]=reinterpret_cast<uint64_t>(&sosos_user_exit_stub);
 saved_instruction_pointer[1]=kKernelCodeSelector;
 saved_instruction_pointer[2]=0x202U;
 saved_instruction_pointer[3]=tss_rsp0();
 saved_instruction_pointer[4]=kKernelDataSelector;
 return true;
}
uint64_t process_current_exit_code() noexcept {
 InterruptGuard guard;
 return current_slot==kNoCurrentProcess||current_slot>=process_capacity?
  static_cast<uint64_t>(-1LL):static_cast<uint64_t>(processes[current_slot].exit_code);
}

}

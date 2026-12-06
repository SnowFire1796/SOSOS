#ifndef SOSOS_USER_RUNTIME_HPP
#define SOSOS_USER_RUNTIME_HPP
#include <stdint.h>
#include "sosos/user_abi.hpp"
namespace sosos::user {
struct Result { int64_t value;constexpr bool ok() const noexcept{return value>=0;} };
inline Result syscall(uint64_t number,uint64_t a0=0U,uint64_t a1=0U,uint64_t a2=0U,uint64_t a3=0U,uint64_t a4=0U,uint64_t a5=0U) noexcept {
 register uint64_t rax __asm__("rax")=number;
 register uint64_t rdi __asm__("rdi")=a0;
 register uint64_t rsi __asm__("rsi")=a1;
 register uint64_t rdx __asm__("rdx")=a2;
 register uint64_t r10 __asm__("r10")=a3;
 register uint64_t r8 __asm__("r8")=a4;
 register uint64_t r9 __asm__("r9")=a5;
 __asm__ volatile("int $0x80":"+a"(rax):"D"(rdi),"S"(rsi),"d"(rdx),"r"(r10),"r"(r8),"r"(r9):"memory","rcx","r11");
 return {static_cast<int64_t>(rax)};
}
[[noreturn]] inline void exit(int64_t code) noexcept { (void)syscall(0U,static_cast<uint64_t>(code));for(;;)__asm__ volatile("pause"); }
inline Result yield() noexcept{return syscall(1U);}
inline Result endpoint_create(uint8_t rights=15U) noexcept{return syscall(13U,rights);}
inline Result process_id(uint64_t child_handle) noexcept{return syscall(14U,child_handle);}
inline Result process_status(uint64_t child_handle,int64_t* exit_code) noexcept{return syscall(15U,child_handle,reinterpret_cast<uint64_t>(exit_code));}
inline Result process_list(uint32_t* process_ids,uint32_t capacity,uint32_t* count) noexcept{return syscall(17U,reinterpret_cast<uint64_t>(process_ids),capacity,reinterpret_cast<uint64_t>(count));}
inline Result process_self_id() noexcept{return syscall(23U);}
inline Result storage_grant(uint64_t child_handle) noexcept{return syscall(18U,child_handle);}
inline Result input_grant(uint64_t child_handle) noexcept{return syscall(24U,child_handle);}
inline Result keyboard_read(uint8_t* output,uint32_t capacity) noexcept{return syscall(25U,reinterpret_cast<uint64_t>(output),capacity);}
inline Result mouse_read(user_abi::MouseReport* output) noexcept{return syscall(27U,reinterpret_cast<uint64_t>(output));}
inline Result shared_create(uint32_t pages) noexcept{return syscall(28U,pages);}
inline Result shared_map(uint64_t handle,uint32_t target_pid,uint64_t virtual_base,
                         uint64_t permissions) noexcept{return syscall(29U,handle,target_pid,virtual_base,permissions);}
inline Result shared_revoke(uint64_t handle) noexcept{return syscall(30U,handle);}
inline Result shared_pin(uint64_t handle) noexcept{return syscall(44U,handle);}
inline Result shared_unpin(uint64_t handle) noexcept{return syscall(45U,handle);}
inline Result shared_info(uint64_t handle,user_abi::SharedInfo* info) noexcept{return syscall(35U,handle,reinterpret_cast<uint64_t>(info));}
inline Result shared_grant(uint64_t handle,uint32_t target_pid) noexcept{return syscall(36U,handle,target_pid);}
inline Result process_alive(uint32_t pid) noexcept{return syscall(37U,pid);}
inline Result identity_set(uint64_t child_handle,const user_abi::ProcessIdentity* identity) noexcept {
 return syscall(38U,child_handle,reinterpret_cast<uint64_t>(identity));
}
inline Result identity_get(uint32_t pid,user_abi::ProcessIdentity* identity) noexcept {
 return syscall(39U,pid,reinterpret_cast<uint64_t>(identity));
}
inline Result permission_check(uint32_t pid,uint32_t permission) noexcept {
 return syscall(40U,pid,permission);
}
inline Result entropy_get(uint8_t* output,uint32_t bytes) noexcept {
 return syscall(42U,reinterpret_cast<uint64_t>(output),bytes);
}
inline Result identity_set_user(uint32_t user_id,const user_abi::ProcessIdentity* identity) noexcept {
 return syscall(43U,user_id,reinterpret_cast<uint64_t>(identity));
}
inline Result display_grant(uint64_t child_handle) noexcept{return syscall(31U,child_handle);}
inline Result display_info(user_abi::DisplayInfo* info) noexcept{return syscall(32U,reinterpret_cast<uint64_t>(info));}
inline Result display_present(const uint32_t* pixels,uint32_t width,uint32_t height,uint32_t stride) noexcept{return syscall(33U,reinterpret_cast<uint64_t>(pixels),width,height,stride);}
inline Result display_present_rect(const uint32_t* pixels,uint32_t x,uint32_t y,uint32_t width,uint32_t height,uint32_t stride) noexcept{return syscall(41U,reinterpret_cast<uint64_t>(pixels),x,y,width,height,stride);}
inline Result block_info(user_abi::BlockInfo* info) noexcept{return syscall(19U,reinterpret_cast<uint64_t>(info));}
inline Result block_read(uint64_t lba,uint8_t* output,uint32_t count=1U) noexcept{return syscall(20U,lba,reinterpret_cast<uint64_t>(output),count);}
inline Result block_write(uint64_t lba,const uint8_t* input,uint32_t count=1U) noexcept{return syscall(21U,lba,reinterpret_cast<uint64_t>(input),count);}
inline Result block_flush() noexcept{return syscall(22U);}
inline Result ipc_transfer(uint64_t endpoint,uint32_t target_process,uint8_t rights) noexcept{return syscall(6U,endpoint,target_process,rights);}
inline Result ipc_revoke(uint64_t endpoint,uint32_t target_process) noexcept{return syscall(26U,endpoint,target_process);}
inline Result console_write(const char* data,uint32_t length) noexcept{return syscall(2U,reinterpret_cast<uint64_t>(data),0U,length);}
inline Result console_read(char* data,uint32_t capacity) noexcept{return syscall(16U,reinterpret_cast<uint64_t>(data),0U,capacity);}
inline Result ipc_send(uint64_t endpoint,const void* data,uint32_t length) noexcept{return syscall(3U,endpoint,reinterpret_cast<uint64_t>(data),length);}
inline Result ipc_send_timed(uint64_t endpoint,const void* data,uint32_t length,uint64_t timeout) noexcept{return syscall(9U,endpoint,reinterpret_cast<uint64_t>(data),length,timeout);}
inline Result ipc_receive(uint64_t endpoint,void* data,uint32_t capacity) noexcept{return syscall(4U,endpoint,reinterpret_cast<uint64_t>(data),capacity);}
inline Result ipc_receive_from(uint64_t endpoint,void* data,uint32_t capacity,uint32_t* sender,uint64_t timeout=UINT64_MAX) noexcept{return syscall(34U,endpoint,reinterpret_cast<uint64_t>(data),capacity,reinterpret_cast<uint64_t>(sender),timeout);}
inline Result ipc_receive_timed(uint64_t endpoint,void* data,uint32_t capacity,uint64_t timeout) noexcept{return syscall(10U,endpoint,reinterpret_cast<uint64_t>(data),capacity,timeout);}
inline Result wait_process(uint64_t process) noexcept{return syscall(5U,process);}
inline Result reap_process(uint64_t process) noexcept{return syscall(7U,process);}
inline Result spawn_sos(const void* image,uint32_t bytes,const char* const* argv,uint32_t argc,const char* const* envp,uint32_t envc) noexcept {
 return syscall(12U,reinterpret_cast<uint64_t>(image),bytes,reinterpret_cast<uint64_t>(argv),argc,reinterpret_cast<uint64_t>(envp),envc);
}
inline Result spawn_sos_suspended(const void* image,uint32_t bytes,const char* const* argv,uint32_t argc,const char* const* envp,uint32_t envc) noexcept {
 return syscall(46U,reinterpret_cast<uint64_t>(image),bytes,reinterpret_cast<uint64_t>(argv),argc,reinterpret_cast<uint64_t>(envp),envc);
}
inline Result resume_process(uint64_t child_handle) noexcept{return syscall(47U,child_handle);}
inline Result terminate_process(uint64_t child_handle,int64_t exit_code) noexcept{return syscall(48U,child_handle,static_cast<uint64_t>(exit_code));}
}
#endif

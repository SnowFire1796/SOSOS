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
inline Result process_self_id() noexcept{return syscall(25U);}
inline Result storage_grant(uint64_t child_handle) noexcept{return syscall(18U,child_handle);}
inline Result storage_stat(const char* path,user_abi::StorageInfo* info) noexcept{return syscall(19U,reinterpret_cast<uint64_t>(path),reinterpret_cast<uint64_t>(info));}
inline Result storage_read(const char* path,uint32_t offset,uint8_t* output,uint32_t capacity) noexcept{return syscall(20U,reinterpret_cast<uint64_t>(path),offset,reinterpret_cast<uint64_t>(output),capacity);}
inline Result storage_write(const char* path,uint32_t offset,const uint8_t* input,uint32_t length) noexcept{return syscall(21U,reinterpret_cast<uint64_t>(path),offset,reinterpret_cast<uint64_t>(input),length);}
inline Result storage_create(const char* path,uint32_t type) noexcept{return syscall(22U,reinterpret_cast<uint64_t>(path),type);}
inline Result storage_remove(const char* path) noexcept{return syscall(23U,reinterpret_cast<uint64_t>(path));}
inline Result storage_list(const char* path,uint32_t index,user_abi::StorageInfo* info) noexcept{return syscall(24U,reinterpret_cast<uint64_t>(path),index,reinterpret_cast<uint64_t>(info));}
inline Result console_read(char* output,uint32_t capacity) noexcept{return syscall(16U,reinterpret_cast<uint64_t>(output),0U,capacity);}
inline Result ipc_transfer(uint64_t endpoint,uint32_t target_process,uint8_t rights) noexcept{return syscall(6U,endpoint,target_process,rights);}
inline Result console_write(const char* data,uint32_t length) noexcept{return syscall(2U,reinterpret_cast<uint64_t>(data),0U,length);}
inline Result ipc_send(uint64_t endpoint,const void* data,uint32_t length) noexcept{return syscall(3U,endpoint,reinterpret_cast<uint64_t>(data),length);}
inline Result ipc_receive(uint64_t endpoint,void* data,uint32_t capacity) noexcept{return syscall(4U,endpoint,reinterpret_cast<uint64_t>(data),capacity);}
inline Result wait_process(uint64_t process) noexcept{return syscall(5U,process);}
inline Result reap_process(uint64_t process) noexcept{return syscall(7U,process);}
inline Result spawn_sos(const void* image,uint32_t bytes,const char* const* argv,uint32_t argc,const char* const* envp,uint32_t envc) noexcept { return syscall(12U,reinterpret_cast<uint64_t>(image),bytes,reinterpret_cast<uint64_t>(argv),argc,reinterpret_cast<uint64_t>(envp),envc); }
}
#endif

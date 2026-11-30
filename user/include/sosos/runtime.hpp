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
inline Result block_info(user_abi::BlockInfo* info) noexcept{return syscall(19U,reinterpret_cast<uint64_t>(info));}
inline Result block_read(uint64_t lba,uint8_t* output,uint32_t count=1U) noexcept{return syscall(20U,lba,reinterpret_cast<uint64_t>(output),count);}
inline Result block_write(uint64_t lba,const uint8_t* input,uint32_t count=1U) noexcept{return syscall(21U,lba,reinterpret_cast<uint64_t>(input),count);}
inline Result block_flush() noexcept{return syscall(22U);}
}
#endif

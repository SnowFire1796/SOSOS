.section .text
.code64
.global sosos_enter_user
.global sosos_user_exit_stub
.extern sosos_set_user_rsp0
.extern sosos_user_exit_cleanup
.section .bss
.align 8
user_saved_kernel_rsp: .quad 0
user_entry_rip: .quad 0
user_entry_rsp: .quad 0
.section .text
sosos_enter_user:
 movq %rsp,user_saved_kernel_rsp(%rip)
 movq %rdi,user_entry_rip(%rip)
 movq %rsi,user_entry_rsp(%rip)
 andq $-16,%rsp
 movq %rsp,%rdi
 call sosos_set_user_rsp0
 testb %al,%al
 jz .Luser_enter_failed
 movq user_entry_rsp(%rip),%rax
 pushq $0x33
 pushq %rax
 pushq $0x202
 pushq $0x2B
 movq user_entry_rip(%rip),%rax
 pushq %rax
 iretq
.Luser_enter_failed:
 movq user_saved_kernel_rsp(%rip),%rsp
 xorq %rax,%rax
 ret
sosos_user_exit_stub:
 movw $0x20,%ax
 movw %ax,%ss
 movq user_saved_kernel_rsp(%rip),%rsp
 andq $-16,%rsp
 call sosos_user_exit_cleanup
 movq user_saved_kernel_rsp(%rip),%rsp
 ret
.section .note.GNU-stack,"",@progbits

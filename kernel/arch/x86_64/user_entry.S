.section .text
.code64
.global sosos_enter_user
.global sosos_user_exit_stub
.extern sosos_set_user_rsp0
sosos_enter_user:
 pushq %rbp
 movq %rsp,%rbp
 pushq %rbx
 pushq %r12
 pushq %r13
 pushq %r14
 pushq %r15
 subq $40,%rsp
 movq %rdi,8(%rsp)
 movq %rsi,16(%rsp)
 movq %rsp,%rdi
 call sosos_set_user_rsp0
 testb %al,%al
 jz .Luser_enter_failed
 movq 8(%rsp),%r11
 movq 16(%rsp),%rax
 pushq $0x33
 pushq %rax
 pushq $0x202
 pushq $0x2B
 pushq %r11
 iretq
.Luser_enter_failed:
 addq $40,%rsp
 popq %r15
 popq %r14
 popq %r13
 popq %r12
 popq %rbx
 popq %rbp
 xorl %eax,%eax
 ret
sosos_user_exit_stub:
 # IRETQ to the same CPL pops RIP/CS/RFLAGS only; skip the residual
 # user RSP/SS words before restoring the saved kernel call frame.
 addq $16,%rsp
 addq $40,%rsp
 popq %r15
 popq %r14
 popq %r13
 popq %r12
 popq %rbx
 popq %rbp
 ret
.section .note.GNU-stack,"",@progbits

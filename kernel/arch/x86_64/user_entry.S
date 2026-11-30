.section .text
.code64
.global sosos_enter_user
.global sosos_user_exit_stub
.extern sosos_set_user_rsp0
sosos_enter_user:
 pushq %rbp
 movq %rsp,%rbp
 subq $32,%rsp
 movq %rbp,0(%rsp)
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
 movq 0(%rsp),%rsp
 popq %rbp
 xorq %rax,%rax
 ret
sosos_user_exit_stub:
 addq $16,%rsp
 movq (%rsp),%rsp
 popq %rbp
 ret
.section .note.GNU-stack,"",@progbits

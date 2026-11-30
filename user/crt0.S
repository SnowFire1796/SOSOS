.section .text.start,"ax",@progbits
.global _start
.type _start,@function
_start:
    xorq %rbp,%rbp
    movq %rsp,%r12
    movq (%r12),%rdi
    leaq 8(%r12),%rsi
    leaq 16(%r12,%rdi,8),%rdx
    call user_main
    movq %rax,%rdi
    xorq %rax,%rax
    int $0x80
1:
    pause
    jmp 1b
.size _start,.-_start
.section .note.GNU-stack,"",@progbits

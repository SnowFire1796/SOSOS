.section .text
.code64
.global isr_default
.global isr_timer
.global isr_exception_table
.extern interrupt_dispatch
.extern exception_dispatch
isr_default:
    pushq $255
    jmp irq_common
isr_timer:
    pushq $32
irq_common:
    cld
    pushq %rax
    pushq %rcx
    pushq %rdx
    pushq %rbx
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq 120(%rsp), %rdi
    movq %rsp, %r12
    andq $-16, %rsp
    call interrupt_dispatch
    movq %r12, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rdi
    popq %rsi
    popq %rbp
    popq %rbx
    popq %rdx
    popq %rcx
    popq %rax
    addq $8, %rsp
    iretq

.macro EXC_NOERR n
.global isr_exc_\n
isr_exc_\n:
    pushq $0
    pushq $\n
    jmp exception_common
.endm
.macro EXC_ERR n
.global isr_exc_\n
isr_exc_\n:
    pushq $\n
    jmp exception_common
.endm
EXC_NOERR 0
EXC_NOERR 1
EXC_NOERR 2
EXC_NOERR 3
EXC_NOERR 4
EXC_NOERR 5
EXC_NOERR 6
EXC_NOERR 7
EXC_ERR 8
EXC_NOERR 9
EXC_ERR 10
EXC_ERR 11
EXC_ERR 12
EXC_ERR 13
EXC_ERR 14
EXC_NOERR 15
EXC_NOERR 16
EXC_ERR 17
EXC_NOERR 18
EXC_NOERR 19
EXC_NOERR 20
EXC_ERR 21
EXC_NOERR 22
EXC_NOERR 23
EXC_NOERR 24
EXC_NOERR 25
EXC_NOERR 26
EXC_NOERR 27
EXC_NOERR 28
EXC_ERR 29
EXC_ERR 30
EXC_NOERR 31
exception_common:
    cld
    pushq %rax
    pushq %rcx
    pushq %rdx
    pushq %rbx
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, %r12
    andq $-16, %rsp
    movq 120(%r12), %rdi
    movq 128(%r12), %rsi
    leaq 136(%r12), %rdx
    call exception_dispatch
    movq %r12, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rdi
    popq %rsi
    popq %rbp
    popq %rbx
    popq %rdx
    popq %rcx
    popq %rax
    addq $16, %rsp
    iretq
.section .rodata
.align 8
isr_exception_table:
    .quad isr_exc_0, isr_exc_1, isr_exc_2, isr_exc_3
    .quad isr_exc_4, isr_exc_5, isr_exc_6, isr_exc_7
    .quad isr_exc_8, isr_exc_9, isr_exc_10, isr_exc_11
    .quad isr_exc_12, isr_exc_13, isr_exc_14, isr_exc_15
    .quad isr_exc_16, isr_exc_17, isr_exc_18, isr_exc_19
    .quad isr_exc_20, isr_exc_21, isr_exc_22, isr_exc_23
    .quad isr_exc_24, isr_exc_25, isr_exc_26, isr_exc_27
    .quad isr_exc_28, isr_exc_29, isr_exc_30, isr_exc_31
.section .note.GNU-stack,"",@progbits

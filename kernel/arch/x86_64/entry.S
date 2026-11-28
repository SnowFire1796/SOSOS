.section .text.boot,"ax",@progbits
.global _start
.global boot_stack
.global boot_stack_top
.type _start,@function
.extern kernel_main

// Entry contract: the loader has entered 64-bit mode, established a usable
// flat address space, and placed a pointer to BootInfoV1 in RDI.
_start:
    cli
    cld
    lea boot_stack_top(%rip), %rsp
    andq $-16, %rsp
    xorq %rbp, %rbp
    call kernel_main

.halt:
    cli
    hlt
    jmp .halt
.size _start, . - _start

.section .bss,"aw",@nobits
.align 16
boot_stack:
    .skip 16384
boot_stack_top:

.section .note.GNU-stack,"",@progbits

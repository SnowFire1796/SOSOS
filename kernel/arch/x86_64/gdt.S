.section .rodata
.align 8
kernel_gdt:
    .quad 0x0000000000000000
    .quad 0x00cf9a000000ffff
    .quad 0x00cf92000000ffff
    .quad 0x00af9a000000ffff
    .quad 0x00cf92000000ffff
kernel_gdt_end:

.align 8
kernel_gdtr:
    .word kernel_gdt_end - kernel_gdt - 1
    .quad kernel_gdt

.section .text
.code64
.global gdt_load
.type gdt_load,@function
gdt_load:
    lgdt kernel_gdtr(%rip)
    pushq $0x18
    leaq 1f(%rip), %rax
    pushq %rax
    lretq
1:
    movw $0x20, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw %ax, %fs
    movw %ax, %gs
    ret
.size gdt_load, .-gdt_load

.section .note.GNU-stack,"",@progbits

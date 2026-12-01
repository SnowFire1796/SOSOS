 .include "build/layout.inc"
.section .text
.code16
.global _start
_start:
    cli
    cld
    xorw %ax, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw $0x7c00, %sp
    movb %dl, boot_drive
    sti
    movw $0x1000, load_segment
    movl $KERNEL_LBA, current_lba
    movw $KERNEL_SECTORS, sectors_left
load_loop:
    cmpw $0, sectors_left
    je loaded
    movw sectors_left, %ax
    cmpw $64, %ax
    jbe chunk_ready
    movw $64, %ax
chunk_ready:
    movw %ax, dap_count
    subw %ax, sectors_left
    movw load_segment, %dx
    movw %dx, dap_segment
    movl current_lba, %eax
    movl %eax, dap_lba
    movl $0, dap_lba+4
    movw $dap, %si
    movb boot_drive, %dl
    movb $0x42, %ah
    int $0x13
    cld
    jc disk_error
    movzwl dap_count, %eax
    addl %eax, current_lba
    shlw $5, %ax
    addw %ax, load_segment
    jmp load_loop
loaded:
    xorw %ax, %ax
    movw %ax, %es
    movw $0x6000, %di
    movl $0, map_count
    xorl %ebx, %ebx
e820_next:
    cmpw $256, map_count
    jae e820_error
    movl $0xe820, %eax
    movl $0x534d4150, %edx
    movl $24, %ecx
    movl $1, 20(%di)
    int $0x15
    cld
    jc e820_error
    cmpl $0x534d4150, %eax
    jne e820_error
    cmpl $20, %ecx
    jb e820_error
    addw $24, %di
    incw map_count
    testl %ebx, %ebx
    jnz e820_next
e820_done:
    cmpw $0, map_count
    je e820_error

    // NX is required: the bootstrap map is non-executable outside the first 2 MiB.
    movl $0x80000000, %eax
    cpuid
    cmpl $0x80000001, %eax
    jb cpu_error
    movl $0x80000001, %eax
    cpuid
    testl $0x00100000, %edx
    jz cpu_error

    inb $0x92, %al
    orb $0x02, %al
    andb $0xfe, %al
    outb %al, $0x92
    cli
    lgdt gdt_descriptor
    movl %cr0, %eax
    orl $1, %eax
    movl %eax, %cr0
    ljmpl $0x08, $protected_mode
.code32
protected_mode:
    cld
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw %ax, %fs
    movw %ax, %gs
    # PML4 + PDPT + 64 page directories: a 64 GiB identity map using
    # 2 MiB leaves. These tables live below 1 MiB and are reserved by PMM.
    # PML4 + PDPT + 512 page directories: a 512 GiB identity map using
    # 2 MiB leaves. The PML4/PDPT live below 1 MiB; the directory pages occupy
    # [2 MiB, 4 MiB), outside the bounded kernel image region.
    movl $0x90000, %edi
    xorl %eax, %eax
    movl $(2*4096/4), %ecx
    rep stosl
    movl $0x200000, %edi
    movl $(512*4096/4), %ecx
    rep stosl
    movl $0x91003, 0x90000

    movl $0x200003, %eax
    movl $0x91000, %edi
    movl $512, %ecx
map_pdpt:
    movl %eax, (%edi)
    movl $0, 4(%edi)
    addl $0x1000, %eax
    addl $8, %edi
    loop map_pdpt

    # The first 2 MiB remains executable for the kernel entry. Every other
    # identity-mapped 2 MiB region is writable but NX from the outset.
    movl $0x00000083, %eax
    xorl %edx, %edx
    movl $0x200000, %edi
    movl %eax, (%edi)
    movl %edx, 4(%edi)
    addl $0x200000, %eax
    adcl $0, %edx
    addl $8, %edi
    movl $262143, %ecx
map_2m:
    movl %eax, (%edi)
    movl %edx, %ebx
    orl $0x80000000, %ebx
    movl %ebx, 4(%edi)
    addl $0x200000, %eax
    adcl $0, %edx
    addl $8, %edi
    loop map_2m

    movl %cr4, %eax
    orl $0x30, %eax
    movl %eax, %cr4
    movl $0x90000, %eax
    movl %eax, %cr3
    movl $0xc0000080, %ecx
    rdmsr
    orl $0x900, %eax
    wrmsr
    movl %cr0, %eax
    orl $0x80000001, %eax
    movl %eax, %cr0
    ljmp $0x18, $long_mode
.code64
long_mode:
    cld
    movw $0x20, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movq $0x8f000, %rsp
    xorq %rbp, %rbp
    movq $0x10000, %rsi
    movq $0x100000, %rdi
    movq $KERNEL_COPY_QWORDS, %rcx
    rep movsq
    movl $KERNEL_BSS_START, %edi
    movl $KERNEL_BSS_SIZE, %ecx
    xorq %rax, %rax
    rep stosb
    movabsq $0x314942534f534f53, %rax
    movq %rax, 0x5000
    movl $1, 0x5008
    movl $56, 0x500c
    movl $1, 0x5010
    movl $0, 0x5014
    movl $0x6000, 0x5018
    movl $0, 0x501c
    movzwl map_count, %eax
    movl %eax, 0x5020
    movl $0, 0x5024
    movl $0x100000, 0x5028
    movl $0, 0x502c
    movl $KERNEL_MEMORY_SIZE, 0x5030
    movl $0, 0x5034
    movq $0x5000, %rdi
    movq $0x100000, %rax
    jmp *%rax
halt64:
    cli
    hlt
    jmp halt64
.code16
disk_error:
    movw $error_msg, %si
    jmp error_print
e820_error:
    movw $e820_error_msg, %si
    jmp error_print
cpu_error:
    movw $cpu_error_msg, %si
error_print:
error_loop:
    lodsb
    testb %al, %al
    jz error_halt
    movb $0x0e, %ah
    movw $0x0007, %bx
    int $0x10
    cld
    jmp error_loop
error_halt:
    cli
1:  hlt
    jmp 1b
error_msg: .asciz "SOSOS: kernel read failed"
e820_error_msg: .asciz "SOSOS: E820 map invalid or incomplete"
cpu_error_msg: .asciz "SOSOS: NX page protection unsupported"
boot_drive: .byte 0
load_segment: .word 0
sectors_left: .word 0
current_lba: .long 0
map_count: .word 0
.align 8
dap: .byte 0x10, 0
dap_count: .word 0
.word 0
dap_segment: .word 0
dap_lba: .quad 0
.align 8
gdt:
    .quad 0x0000000000000000
    .quad 0x00cf9a000000ffff
    .quad 0x00cf92000000ffff
    .quad 0x00af9a000000ffff
    .quad 0x00cf92000000ffff
gdt_end:
gdt_descriptor:
    .word gdt_end-gdt-1
    .long gdt

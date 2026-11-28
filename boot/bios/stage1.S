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
    sti
    movb %dl, boot_drive
    movw $0x0000, %ax
    movw %ax, %es
    movl $1, dap_lba
    movw $STAGE2_SECTORS, dap_count
    movw $0x8000, dap_offset
    movw $0x0000, dap_segment
    movw $dap, %si
    movb boot_drive, %dl
    movb $0x42, %ah
    int $0x13
    cld
    jc disk_error
    ljmp $0x0000, $0x8000
disk_error:
    movw $error_msg, %si
print_error:
    lodsb
    testb %al, %al
    jz halt
    movb $0x0e, %ah
    movw $0x0007, %bx
    int $0x10
    cld
    jmp print_error
halt:
    cli
1:  hlt
    jmp 1b
boot_drive: .byte 0
error_msg: .asciz "SOSOS: stage2 read failed"
.align 4
dap:
    .byte 0x10, 0
dap_count: .word STAGE2_SECTORS
dap_offset: .word 0x8000
dap_segment: .word 0
dap_lba: .quad 1
.org 510
.word 0xaa55

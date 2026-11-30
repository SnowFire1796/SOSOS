OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)
SECTIONS {
 . = 0x40000000;
 .text : { *(.text .text.*) }
 . = 0x41000000;
 .rodata : { *(.rodata .rodata.*) }
 . = 0x42000000;
 .data : { *(.data .data.*) }
 .bss (NOLOAD) : { *(COMMON) *(.bss .bss.*) }
 /DISCARD/ : { *(.comment) *(.eh_frame .eh_frame.*) *(.note .note.*) }
}

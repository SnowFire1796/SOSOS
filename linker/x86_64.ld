OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)
SECTIONS {
 . = 0x00100000;
 __kernel_start = .;
 .text ALIGN(0x1000) : { KEEP(*(.text.boot)) *(.text .text.*) }
 .rodata ALIGN(0x1000) : { *(.rodata .rodata.*) }
 .data ALIGN(0x1000) : { *(.data .data.*) }
 .bss ALIGN(0x1000) (NOLOAD) : { __bss_start = .; *(COMMON) *(.bss .bss.*) . = ALIGN(0x1000); __bss_end = .; }
 __kernel_end = .;
 __bss_size = __bss_end - __bss_start;
 /DISCARD/ : { *(.comment) *(.eh_frame .eh_frame.*) *(.note .note.*) }
}

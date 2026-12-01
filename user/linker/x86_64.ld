OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)
SECTIONS {
  . = 0x1000000000;
 .text : { *(.text .text.*) }
  . = 0x1010000000;
 .rodata : { *(.rodata .rodata.*) }
  . = 0x1020000000;
 .data : { *(.data .data.*) }
 .bss (NOLOAD) : { *(COMMON) *(.bss .bss.*) }
 /DISCARD/ : { *(.comment) *(.eh_frame .eh_frame.*) *(.note .note.*) }
}

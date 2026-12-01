OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)
SECTIONS {
  . = 0x1000000000;
 .text : { *(.text .text.*) *(.ltext .ltext.*) }
  . = 0x1001000000;
 .rodata : { *(.rodata .rodata.*) *(.lrodata .lrodata.*) }
  . = 0x1002000000;
 .data : { *(.data .data.*) *(.ldata .ldata.*) }
 .bss (NOLOAD) : { *(COMMON) *(.bss .bss.*) *(.lbss .lbss.*) }
 /DISCARD/ : { *(.comment) *(.eh_frame .eh_frame.*) *(.note .note.*) }
}

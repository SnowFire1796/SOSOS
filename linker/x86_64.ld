OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)
SECTIONS {
 . = 0x00100000;
 __kernel_start = .;
 .text ALIGN(0x1000) : {
   __text_start = .;
   KEEP(*(.text.boot))
   *(.text .text.*)
   . = ALIGN(0x1000);
   __text_end = .;
 }
 .rodata ALIGN(0x1000) : {
   __rodata_start = .;
   *(.rodata .rodata.*)
   . = ALIGN(0x1000);
   __rodata_end = .;
 }
 .data ALIGN(0x1000) : {
   __data_start = .;
   *(.data .data.*)
   . = ALIGN(0x1000);
   __data_end = .;
 }
 .bss ALIGN(0x1000) (NOLOAD) : {
   __bss_start = .;
   *(COMMON)
   *(.bss .bss.*)
   . = ALIGN(0x1000);
   __bss_end = .;
 }
 __kernel_end = .;
 __bss_size = __bss_end - __bss_start;
 /DISCARD/ : { *(.comment) *(.eh_frame .eh_frame.*) *(.note .note.*) }
}

.section .rodata
.balign 16
.global sosos_console_service_start
.global sosos_console_service_end
sosos_console_service_start:
.incbin "build/console.sos"
sosos_console_service_end:
.section .note.GNU-stack,"",@progbits

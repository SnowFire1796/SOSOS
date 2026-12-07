.section .rodata
.balign 16
.global sosos_console_service_start
.global sosos_console_service_end
.global sosos_filesystem_service_start
.global sosos_filesystem_service_end
.global sosos_input_service_start
.global sosos_input_service_end
.global sosos_display_service_start
.global sosos_display_service_end
.global sosos_font_service_start
.global sosos_font_service_end
.global sosos_window_manager_service_start
.global sosos_window_manager_service_end
sosos_console_service_start:
.incbin "build/console.sos"
sosos_console_service_end:
.balign 16
sosos_filesystem_service_start:
.incbin "build/filesystem.sos"
sosos_filesystem_service_end:
.balign 16
sosos_input_service_start:
.incbin "build/input.sos"
sosos_input_service_end:
.balign 16
sosos_display_service_start:
.incbin "build/display.sos"
sosos_display_service_end:
.balign 16
sosos_font_service_start:
.incbin "build/font.sos"
sosos_font_service_end:
.balign 16
sosos_window_manager_service_start:
.incbin "build/window_manager.sos"
sosos_window_manager_service_end:
.section .note.GNU-stack,"",@progbits

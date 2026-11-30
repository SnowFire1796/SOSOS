.section .rodata
.balign 16
.global sosos_init_image_start
.global sosos_init_image_end
sosos_init_image_start:
.incbin "build/init.sos"
sosos_init_image_end:
.section .note.GNU-stack,"",@progbits

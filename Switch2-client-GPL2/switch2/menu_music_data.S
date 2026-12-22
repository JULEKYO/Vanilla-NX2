.section .rodata.menu_music,"a",%progbits
.balign 16
.global vanilla_menu_opus_start
.global vanilla_menu_opus_end
vanilla_menu_opus_start:
.incbin "switch2/menu.opus"
vanilla_menu_opus_end:

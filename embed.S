/* embed.S - embute data/game.bin e data/tex.bin dentro do ELF */
    .section .rodata
    .balign 64
    .global game_bin_start
    .global game_bin_end
game_bin_start:
    .incbin "data/game.bin"
game_bin_end:
    .balign 64
    .global tex_bin_start
    .global tex_bin_end
tex_bin_start:
    .incbin "data/tex.bin"
tex_bin_end:
    .byte 0

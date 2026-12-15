.include "hdr.inc"

.section ".rodata1" superfree

tileset_til:
.incbin "gfx/tileset.pic"
tileset_til_end:

tileset_pal:
.incbin "gfx/tileset.pal"
tileset_pal_end:

sprites_til:
.incbin "gfx/sprites.pic"
sprites_til_end:

sprites_pal:
.incbin "gfx/sprites.pal"
sprites_pal_end:

.ends

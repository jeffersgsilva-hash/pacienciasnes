.include "hdr.asm"

.section ".rodata_sfx" superfree

sfx_click_brr:
.incbin "sfx/sfx_click.brr"
sfx_click_brr_end:

sfx_card_brr:
.incbin "sfx/sfx_card.brr"
sfx_card_brr_end:

sfx_stack_brr:
.incbin "sfx/sfx_stack.brr"
sfx_stack_brr_end:

sfx_error_brr:
.incbin "sfx/sfx_error.brr"
sfx_error_brr_end:

sfx_win_brr:
.incbin "sfx/sfx_win.brr"
sfx_win_brr_end:

sfx_bgm_brr:
.incbin "sfx/sfx_bgm.brr"
sfx_bgm_brr_end:

.ends

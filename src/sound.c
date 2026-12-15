#include "sound.h"

extern char sfx_click_brr, sfx_click_brr_end;
extern char sfx_card_brr,  sfx_card_brr_end;
extern char sfx_stack_brr, sfx_stack_brr_end;
extern char sfx_error_brr, sfx_error_brr_end;
extern char sfx_win_brr,   sfx_win_brr_end;

static brrsamples sfx_table[5];
static u8 sound_enabled = 1;

void soundInit(void) {
    // Boot SPC700 sound driver and allocate ARAM sound table
    spcBoot();
    spcAllocateSoundRegion(39);

    // Register 16kHz BRR sound effects in SPC700 ARAM
    // Pitch parameter: 4 = 16000 Hz in PVSnesLib spcSetSoundEntry
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_click_brr_end - &sfx_click_brr), (u8*)&sfx_click_brr, &sfx_table[SFX_CLICK]);
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_card_brr_end  - &sfx_card_brr),  (u8*)&sfx_card_brr,  &sfx_table[SFX_CARD]);
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_stack_brr_end - &sfx_stack_brr), (u8*)&sfx_stack_brr, &sfx_table[SFX_STACK]);
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_error_brr_end - &sfx_error_brr), (u8*)&sfx_error_brr, &sfx_table[SFX_ERROR]);
    spcSetSoundEntry(15, 12, 4, (u16)(&sfx_win_brr_end  - &sfx_win_brr),   (u8*)&sfx_win_brr,   &sfx_table[SFX_WIN]);

    sound_enabled = 1;
}

void soundPlay(u8 sfxId) {
    if (!sound_enabled || sfxId >= 5) return;
    spcPlaySound(sfxId);
}

void soundUpdate(void) {
    // Must be called once per frame to keep SPC700 FIFO synchronized
    spcProcess();
}

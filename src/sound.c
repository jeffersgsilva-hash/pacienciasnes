#include "sound.h"

extern char sfx_click_brr, sfx_click_brr_end;
extern char sfx_card_brr,  sfx_card_brr_end;
extern char sfx_stack_brr, sfx_stack_brr_end;
extern char sfx_error_brr, sfx_error_brr_end;
extern char sfx_win_brr,   sfx_win_brr_end;
extern char sfx_bgm_brr,   sfx_bgm_brr_end;

static brrsamples sfx_table[6];
static u8 sound_enabled = 1;
static u8 bgm_playing = 0;
static u16 bgm_timer = 0;

void soundInit(void) {
    // Boot SPC700 sound driver and allocate ARAM sound table
    spcBoot();
    spcAllocateSoundRegion(45);

    // Pitch da PVSnesLib: 1..6 (hz = pitch * 2000). Maximo 12 kHz.
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_click_brr_end - &sfx_click_brr), (u8*)&sfx_click_brr, &sfx_table[SFX_CLICK]);
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_card_brr_end  - &sfx_card_brr),  (u8*)&sfx_card_brr,  &sfx_table[SFX_CARD]);
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_stack_brr_end - &sfx_stack_brr), (u8*)&sfx_stack_brr, &sfx_table[SFX_STACK]);
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_error_brr_end - &sfx_error_brr), (u8*)&sfx_error_brr, &sfx_table[SFX_ERROR]);
    spcSetSoundEntry(15, 12, 4, (u16)(&sfx_win_brr_end  - &sfx_win_brr),   (u8*)&sfx_win_brr,   &sfx_table[SFX_WIN]);
    spcSetSoundEntry(9, 8, 4, (u16)(&sfx_bgm_brr_end   - &sfx_bgm_brr),   (u8*)&sfx_bgm_brr,   &sfx_table[SFX_BGM]);

    // spcSetSoundEntry deixa o ponteiro da tabela apontando para a ULTIMA entrada.
    // spcPlaySound(i) le tabela[i], entao a tabela precisa apontar para o inicio do array.
    spcSetSoundTableEntry(&sfx_table[0]);

    sound_enabled = 1;
    bgm_playing = 0;
    bgm_timer = 0;
}

void soundPlay(u8 sfxId) {
    if (!sound_enabled || sfxId >= 6) return;
    spcPlaySound(sfxId);
}

void soundBgmStart(void) {
    if (!sound_enabled) return;
    bgm_playing = 1;
    bgm_timer = 0;
    spcPlaySound(SFX_BGM);
}

void soundBgmStop(void) {
    bgm_playing = 0;
    bgm_timer = 0;
    spcStop();
}

void soundUpdate(void) {
    if (sound_enabled && bgm_playing) {
        // Re-trigger loop every ~10 seconds (600 frames at 60Hz) so background music keeps playing smoothly
        bgm_timer++;
        if (bgm_timer >= 600) {
            bgm_timer = 0;
            spcPlaySound(SFX_BGM);
        }
    }
    // Must be called once per frame to keep SPC700 FIFO synchronized
    spcProcess();
}

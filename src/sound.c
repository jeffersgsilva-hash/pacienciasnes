#include "sound.h"
#include "../music/soundbank.h"

extern char SOUNDBANK__;

extern char sfx_click_brr, sfx_click_brr_end;
extern char sfx_card_brr,  sfx_card_brr_end;
extern char sfx_stack_brr, sfx_stack_brr_end;
extern char sfx_error_brr, sfx_error_brr_end;
extern char sfx_win_brr,   sfx_win_brr_end;

static brrsamples sfx_table[5];
static u8 sound_enabled = 1;
static u8 music_on = 0;
#define MUSIC_VOLUME 110   // 0..255: baixo o bastante para os efeitos aparecerem

void soundInit(void) {
    // Boot SPC700 sound driver and allocate ARAM sound table
    spcBoot();
    spcSetBank(&SOUNDBANK__);
    spcAllocateSoundRegion(39);   // (para o modulo de musica) -> chamar ANTES de spcLoad

    // Pitch da PVSnesLib: 1..6 (hz = pitch * 2000). Maximo 12 kHz.
    // Os WAVs devem ser 8 kHz (pitch 4) ou 12 kHz (pitch 6); 16 kHz toca grave/lento.
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_click_brr_end - &sfx_click_brr), (u8*)&sfx_click_brr, &sfx_table[SFX_CLICK]);
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_card_brr_end  - &sfx_card_brr),  (u8*)&sfx_card_brr,  &sfx_table[SFX_CARD]);
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_stack_brr_end - &sfx_stack_brr), (u8*)&sfx_stack_brr, &sfx_table[SFX_STACK]);
    spcSetSoundEntry(15, 8, 4, (u16)(&sfx_error_brr_end - &sfx_error_brr), (u8*)&sfx_error_brr, &sfx_table[SFX_ERROR]);
    spcSetSoundEntry(15, 12, 4, (u16)(&sfx_win_brr_end  - &sfx_win_brr),   (u8*)&sfx_win_brr,   &sfx_table[SFX_WIN]);

    // spcSetSoundEntry deixa o ponteiro da tabela apontando para a ULTIMA entrada.
    // spcPlaySound(i) le tabela[i], entao a tabela precisa apontar para o inicio do array.
    spcSetSoundTableEntry(&sfx_table[0]);

    sound_enabled = 1;

    // Musica de fundo (blues de bar), em loop
    spcStop();
    spcLoad(MOD_BAR);
    spcSetModuleVolume(MUSIC_VOLUME);
    spcPlay(0);
    music_on = 1;
}

void soundMusicSet(u8 on) {
    if (on && !music_on) { spcPlay(0); music_on = 1; }
    else if (!on && music_on) { spcStop(); music_on = 0; }
}
u8 soundMusicGet(void) { return music_on; }

void soundPlay(u8 sfxId) {
    if (!sound_enabled || sfxId >= 5) return;
    spcPlaySound(sfxId);
}

void soundSetEnabled(u8 on) { sound_enabled = on ? 1 : 0; }
u8 soundGetEnabled(void) { return sound_enabled; }

void soundUpdate(void) {
    // Must be called once per frame to keep SPC700 FIFO synchronized
    spcProcess();
}

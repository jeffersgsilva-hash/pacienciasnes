#ifndef SOUND_H
#define SOUND_H

#include <snes.h>

// Sound effect IDs
#define SFX_CLICK 0   // Cursor click / select card
#define SFX_CARD  1   // Draw from stock / flip card / move on tableau
#define SFX_STACK 2   // Card placed onto Foundation
#define SFX_ERROR 3   // Invalid move / blocked action
#define SFX_WIN   4   // Victory fanfare
#define SFX_BGM   5   // Background loop track

void soundInit(void);
void soundPlay(u8 sfxId);
void soundBgmStart(void);
void soundBgmStop(void);
void soundUpdate(void);

#endif

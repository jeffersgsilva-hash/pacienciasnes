#ifndef PACIENCIA_MOUSE_H
#define PACIENCIA_MOUSE_H

#include <snes.h>

/*
 * NOTA: a PVSnesLib (snes/input.h) ja exporta mouseCycleSensitivity(u16 port),
 * mouseSetSensitivity(), initMouse(), mouseConnect[], mouse_x[] etc.
 * Todos os simbolos deste modulo usam o prefixo "pm" para nunca colidir com a lib.
 */

typedef struct {
    u8 connected;
    u8 port;
    u8 sensitivity;
    s16 x;
    s16 y;
    u8 left_held;
    u8 left_pressed;
    u8 left_released;
    u8 right_held;
    u8 right_pressed;
    u8 double_clicked;
} SnesMouseState;

extern SnesMouseState g_mouse;

void pmInit(void);
void pmUpdate(void);
void pmCycleSensitivity(void);

#endif

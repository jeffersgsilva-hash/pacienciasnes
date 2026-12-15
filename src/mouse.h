#ifndef MOUSE_H
#define MOUSE_H

#include <snes.h>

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

void mouseInit(void);
void mouseUpdate(void);
void mouseCycleSensitivity(void);

#endif

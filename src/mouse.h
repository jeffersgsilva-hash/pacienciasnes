#ifndef MOUSE_H
#define MOUSE_H

#include <snes.h>

typedef struct {
    u8 connected;       // 1 if SNES Mouse detected on Port 1 or Port 2
    u8 port;            // 0 = Port 1 ($4016), 1 = Port 2 ($4017)
    u8 sensitivity;     // 0 = Slow, 1 = Medium, 2 = Fast
    s16 x;              // Cursor X (0..255)
    s16 y;              // Cursor Y (0..223)
    u8 left_held;       // Left button currently down
    u8 left_pressed;    // Left button rising edge (just clicked)
    u8 left_released;   // Left button falling edge
    u8 right_held;      // Right button currently down
    u8 right_pressed;   // Right button rising edge (cycle sensitivity / shortcut)
    u8 double_clicked;  // 1 on frame where double-click occurred
} SnesMouseState;

extern SnesMouseState g_mouse;

void mouseInit(void);
void mouseUpdate(void);
void mouseCycleSensitivity(void);

#endif

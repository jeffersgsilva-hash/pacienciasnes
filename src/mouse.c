#include "mouse.h"

SnesMouseState g_mouse;

static u8 prev_left = 0;
static u8 prev_right = 0;
static u16 dbl_click_timer = 0;
static u8 click_stage = 0;

// Hardware register pointers for manual serial controller port reading
#define REG_JOYWR   (*(volatile u8*)0x4016)
#define REG_JOYA    (*(volatile u8*)0x4016)
#define REG_JOYB    (*(volatile u8*)0x4017)
#define REG_HVBJOY  (*(volatile u8*)0x4212)

static u32 readRawSerial32(u8 port) {
    u32 data = 0;
    u8 i;
    volatile u8 dummy;

    // Wait for auto-joypad read to finish if enabled
    while (REG_HVBJOY & 0x01) {}

    // Latch controller shift register
    REG_JOYWR = 0x01;
    // Small delay for latch stability
    dummy = REG_JOYWR;
    REG_JOYWR = 0x00;

    // Clock out 32 bits MSB first
    for (i = 0; i < 32; i++) {
        data <<= 1;
        if (port == 0) {
            if (REG_JOYA & 0x01) data |= 1;
        } else {
            if (REG_JOYB & 0x01) data |= 1;
        }
    }
    return data;
}

void mouseInit(void) {
    g_mouse.connected = 0;
    g_mouse.port = 0;
    g_mouse.sensitivity = 1;
    g_mouse.x = 128;
    g_mouse.y = 112;
    g_mouse.left_held = 0;
    g_mouse.left_pressed = 0;
    g_mouse.left_released = 0;
    g_mouse.right_held = 0;
    g_mouse.right_pressed = 0;
    g_mouse.double_clicked = 0;
    prev_left = 0;
    prev_right = 0;
    dbl_click_timer = 0;
    click_stage = 0;
}

void mouseCycleSensitivity(void) {
    // Clocking $4016 while latch ($4016 bit 0) is HIGH cycles SNES Mouse sensitivity (0 -> 1 -> 2 -> 0)
    volatile u8 dummy;
    REG_JOYWR = 0x01;
    if (g_mouse.port == 0) {
        dummy = REG_JOYA;
    } else {
        dummy = REG_JOYB;
    }
    REG_JOYWR = 0x00;
    g_mouse.sensitivity = (g_mouse.sensitivity + 1) % 3;
}

void mouseUpdate(void) {
    u32 raw0, raw1, raw;
    u8 sig;
    u8 cur_left = 0;
    u8 cur_right = 0;
    s16 dx = 0, dy = 0;

    // Probe Port 1 first, then Port 2 (allows Mouse in Port 1 OR Port 2!)
    raw0 = readRawSerial32(0);
    if (((raw0 >> 16) & 0x000F) == 0x0001) {
        g_mouse.connected = 1;
        g_mouse.port = 0;
        raw = raw0;
    } else {
        raw1 = readRawSerial32(1);
        if (((raw1 >> 16) & 0x000F) == 0x0001) {
            g_mouse.connected = 1;
            g_mouse.port = 1;
            raw = raw1;
        } else {
            g_mouse.connected = 0;
            raw = raw0;
        }
    }

    if (g_mouse.connected) {
        // SNES Mouse 32-bit layout (MSB first):
        // Bits 31..24: 00000000
        // Bit 23: Right button (1 = pressed)
        // Bit 22: Left button (1 = pressed)
        // Bits 21..20: Speed (00=slow, 01=med, 10=fast)
        // Bits 19..16: Signature 0001
        // Bit 15: Y direction (1 = up/negative, 0 = down/positive)
        // Bits 14..8: Y displacement magnitude (0..127)
        // Bit 7: X direction (1 = left/negative, 0 = right/positive)
        // Bits 6..0: X displacement magnitude (0..127)

        cur_right = (raw & (1UL << 23)) ? 1 : 0;
        cur_left  = (raw & (1UL << 22)) ? 1 : 0;
        g_mouse.sensitivity = (u8)((raw >> 20) & 0x03);

        u8 y_neg = (raw & (1UL << 15)) ? 1 : 0;
        s16 y_mag = (s16)((raw >> 8) & 0x7F);
        dy = y_neg ? -y_mag : y_mag;

        u8 x_neg = (raw & (1UL << 7)) ? 1 : 0;
        s16 x_mag = (s16)(raw & 0x7F);
        dx = x_neg ? -x_mag : x_mag;
    } else {
        // Fallback: Standard SNES Controller on Port 1 (D-Pad moves cursor, A/B = Left Click, Y/X = Right Click)
        u16 pad = (u16)(raw0 >> 16);
        u8 speed = (pad & KEY_R) ? 4 : 2;
        if (pad & KEY_LEFT)  dx = -speed;
        if (pad & KEY_RIGHT) dx = speed;
        if (pad & KEY_UP)    dy = -speed;
        if (pad & KEY_DOWN)  dy = speed;
        cur_left  = (pad & (KEY_A | KEY_B)) ? 1 : 0;
        cur_right = (pad & (KEY_X | KEY_Y | KEY_SELECT)) ? 1 : 0;
    }

    // Integrate cursor coordinates & clamp to SNES 256x224 safe area
    g_mouse.x += dx;
    g_mouse.y += dy;
    if (g_mouse.x < 2)   g_mouse.x = 2;
    if (g_mouse.x > 250) g_mouse.x = 250;
    if (g_mouse.y < 2)   g_mouse.y = 2;
    if (g_mouse.y > 218) g_mouse.y = 218;

    // Edge detection
    g_mouse.left_held     = cur_left;
    g_mouse.left_pressed  = (cur_left && !prev_left) ? 1 : 0;
    g_mouse.left_released = (!cur_left && prev_left) ? 1 : 0;

    g_mouse.right_held    = cur_right;
    g_mouse.right_pressed = (cur_right && !prev_right) ? 1 : 0;

    // Double-click detector (18 frames ~= 300ms at 60Hz, matching Unity's doubleClickTime = 0.3f)
    g_mouse.double_clicked = 0;
    if (click_stage == 1) {
        dbl_click_timer++;
        if (dbl_click_timer > 18) {
            click_stage = 0;
            dbl_click_timer = 0;
        }
    }
    if (g_mouse.left_pressed) {
        if (click_stage == 0) {
            click_stage = 1;
            dbl_click_timer = 0;
        } else if (click_stage == 1 && dbl_click_timer <= 18) {
            g_mouse.double_clicked = 1;
            click_stage = 0;
            dbl_click_timer = 0;
        }
    }

    prev_left = cur_left;
    prev_right = cur_right;
}

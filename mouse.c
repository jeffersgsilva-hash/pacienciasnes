#include "mouse.h"

/*
 * Driver de mouse baseado na API da PVSnesLib.
 * O ISR de VBlank da lib (com initMouse ativo) le o mouse com o timing correto e
 * preenche mouseConnect[], mouseButton[], mousePressed[], mouse_x[], mouse_y[].
 * Nao ler $4016/$4017 manualmente aqui: isso competiria com o ISR.
 */

SnesMouseState g_mouse;

static u8 prev_left = 0;
static u8 prev_right = 0;
static u16 dbl_click_timer = 0;
static u8 click_stage = 0;

#define DBL_CLICK_FRAMES 18

// Deslocamento do mouse: bit7 = direcao (1 = esquerda/cima), bits 0..6 = magnitude
static s16 mouseDelta(u8 v) {
    s16 mag = (s16)(v & 0x7F);
    return (v & 0x80) ? -mag : mag;
}

void pmInit(void) {
    g_mouse.connected = 0;
    g_mouse.port = 0;
    g_mouse.sensitivity = MOUSE_MEDIUM;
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

    // Habilita leitura de mouse no ISR de VBlank (sensibilidade inicial: media)
    initMouse(MOUSE_MEDIUM);
}

void pmCycleSensitivity(void) {
    if (g_mouse.connected) {
        mouseCycleSensitivity((u16)g_mouse.port); // funcao da PVSnesLib
    }
}

void pmUpdate(void) {
    u8 cur_left = 0;
    u8 cur_right = 0;
    s16 dx = 0, dy = 0;
    u16 pad;
    u8 speed;

    if (mouseConnect[0]) {
        g_mouse.connected = 1;
        g_mouse.port = 0;
    } else if (mouseConnect[1]) {
        g_mouse.connected = 1;
        g_mouse.port = 1;
    } else {
        g_mouse.connected = 0;
    }

    if (g_mouse.connected) {
        u8 p = g_mouse.port;
        cur_left  = (mousePressed[p] & mouse_L) ? 1 : 0;
        cur_right = (mousePressed[p] & mouse_R) ? 1 : 0;
        g_mouse.sensitivity = mouseSensitivity[p];
        dx = mouseDelta(mouse_x[p]);
        dy = mouseDelta(mouse_y[p]);
    } else {
        // Fallback: controle padrao na porta 1
        pad = padsCurrent(0);
        speed = (pad & KEY_R) ? 4 : 2;
        if (pad & KEY_LEFT)  dx = -speed;
        if (pad & KEY_RIGHT) dx = speed;
        if (pad & KEY_UP)    dy = -speed;
        if (pad & KEY_DOWN)  dy = speed;
        cur_left  = (pad & (KEY_A | KEY_B)) ? 1 : 0;
        cur_right = (pad & (KEY_X | KEY_Y | KEY_SELECT)) ? 1 : 0;
    }

    g_mouse.x += dx;
    g_mouse.y += dy;
    if (g_mouse.x < 2)   g_mouse.x = 2;
    if (g_mouse.x > 250) g_mouse.x = 250;
    if (g_mouse.y < 2)   g_mouse.y = 2;
    if (g_mouse.y > 218) g_mouse.y = 218;

    g_mouse.left_held     = cur_left;
    g_mouse.left_pressed  = (cur_left && !prev_left) ? 1 : 0;
    g_mouse.left_released = (!cur_left && prev_left) ? 1 : 0;

    g_mouse.right_held    = cur_right;
    g_mouse.right_pressed = (cur_right && !prev_right) ? 1 : 0;

    g_mouse.double_clicked = 0;
    if (click_stage == 1) {
        dbl_click_timer++;
        if (dbl_click_timer > DBL_CLICK_FRAMES) {
            click_stage = 0;
            dbl_click_timer = 0;
        }
    }
    if (g_mouse.left_pressed) {
        if (click_stage == 0) {
            click_stage = 1;
            dbl_click_timer = 0;
        } else {
            g_mouse.double_clicked = 1;
            click_stage = 0;
            dbl_click_timer = 0;
        }
    }

    prev_left = cur_left;
    prev_right = cur_right;
}

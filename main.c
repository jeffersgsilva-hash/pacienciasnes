#include <snes.h>
#include "mouse.h"
#include "solitaire.h"
#include "sound.h"

extern char tileset_til, tileset_til_end;
extern char tileset_pal, tileset_pal_end;
extern char sprites_til, sprites_til_end;
extern char sprites_pal, sprites_pal_end;

// 32x32 tilemap buffer in WRAM (transferred via DMA to VRAM during VBlank)
static u16 bg_map[1024];
static u16 frame_counter = 0;
static u8 title_mouse_state = 0xFF;

// Helper to write a single tile at (tx, ty)
static void setTile(u8 tx, u8 ty, u16 tileIdx) {
    if (tx < 32 && ty < 32) {
        bg_map[(u16)ty * 32 + tx] = tileIdx;
    }
}

// Draw ASCII text string on BG1 using font tiles at index 64..127
static void drawText(u8 tx, u8 ty, const char *str) {
    while (*str) {
        char ch = *str++;
        if (ch >= 32 && ch < 96) {
            setTile(tx++, ty, (u16)(64 + (ch - 32)));
        } else {
            setTile(tx++, ty, 64);
        }
    }
}

// Draw 3-digit integer
static void drawNum3(u8 tx, u8 ty, u16 val) {
    char buf[4];
    if (val > 999) val = 999;
    buf[0] = (char)('0' + (val / 100) % 10);
    buf[1] = (char)('0' + (val / 10) % 10);
    buf[2] = (char)('0' + (val % 10));
    buf[3] = 0;
    drawText(tx, ty, buf);
}

// Draw empty card slot outline (3x4 tiles)
static void drawEmptySlot(u8 tx, u8 ty) {
    setTile(tx + 0, ty + 0, 2);
    setTile(tx + 1, ty + 0, 3);
    setTile(tx + 2, ty + 0, 4);

    setTile(tx + 0, ty + 1, 5);
    setTile(tx + 1, ty + 1, 0);
    setTile(tx + 2, ty + 1, 6);

    setTile(tx + 0, ty + 2, 5);
    setTile(tx + 1, ty + 2, 0);
    setTile(tx + 2, ty + 2, 6);

    setTile(tx + 0, ty + 3, 7);
    setTile(tx + 1, ty + 3, 8);
    setTile(tx + 2, ty + 3, 9);
}

// Draw face-down card back (3x4 tiles, indices 10..21)
static void drawCardBack(u8 tx, u8 ty) {
    u8 r, c, idx = 10;
    for (r = 0; r < 4; r++) {
        for (c = 0; c < 3; c++) {
            setTile(tx + c, ty + r, idx++);
        }
    }
}

// Draw face-up card (3x4 tiles)
static void drawCardFront(u8 tx, u8 ty, Card card) {
    u8 isRed = (card.suit == 1 || card.suit == 2) ? 1 : 0;
    u16 rankTile = (u16)(34 + (isRed ? 0 : 13) + (card.value - 1));
    u16 miniSuitTile = (u16)(60 + card.suit);
    u16 bigSuitTile = (u16)(30 + card.suit);

    // Row 0: Rank + Mini-suit + Top-right corner
    setTile(tx + 0, ty + 0, rankTile);
    setTile(tx + 1, ty + 0, miniSuitTile);
    setTile(tx + 2, ty + 0, 23);

    // Row 1: Left border + Center suit pip + Right border
    setTile(tx + 0, ty + 1, 24);
    setTile(tx + 1, ty + 1, bigSuitTile);
    setTile(tx + 2, ty + 1, 26);

    // Row 2: Left border + White center + Right border
    setTile(tx + 0, ty + 2, 24);
    setTile(tx + 1, ty + 2, 25);
    setTile(tx + 2, ty + 2, 26);

    // Row 3: Bottom border
    setTile(tx + 0, ty + 3, 27);
    setTile(tx + 1, ty + 3, 28);
    setTile(tx + 2, ty + 3, 29);
}

// Render complete game board into bg_map[]
static void renderBoard(void) {
    u16 i;
    u8 col, row;

    // 1. Fill green felt table with subtle texture
    for (i = 0; i < 1024; i++) {
        bg_map[i] = ((i + (i >> 5)) & 0x07) == 0 ? 1 : 0;
    }

    // 2. Top HUD Bar (Row 0)
    drawText(1, 0, "PTS:");
    drawNum3(5, 0, g_game.score);

    drawText(9, 0, "MOV:");
    drawNum3(13, 0, g_game.moves);

    // Interactive HUD buttons
    drawText(22, 0, "NOVO");
    drawText(27, 0, (g_game.drawCount == MODE_DRAW_1) ? "M:1" : "M:3");

    // 3. Stock Pile at (tx=2, ty=2)
    if (g_game.stockCount > 0) {
        drawCardBack(2, 2);
    } else {
        drawEmptySlot(2, 2);
    }

    // 4. Waste Pile at (tx=6, ty=2) - fans up to 3 cards in Draw-3 mode
    if (g_game.wasteCount == 0) {
        drawEmptySlot(6, 2);
    } else {
        u8 showCount = (g_game.drawCount == MODE_DRAW_3) ? 3 : 1;
        if (showCount > g_game.wasteCount) showCount = g_game.wasteCount;
        u8 startIdx = g_game.wasteCount - showCount;
        for (i = 0; i < showCount; i++) {
            drawCardFront((u8)(6 + i * 2), 2, g_game.waste[startIdx + i]);
        }
    }

    // 5. Foundation Piles 0..3 at (tx=14 + col*4, ty=2)
    for (col = 0; col < 4; col++) {
        u8 tx = (u8)(14 + col * 4);
        u8 cnt = g_game.foundationCount[col];
        if (cnt == 0) {
            drawEmptySlot(tx, 2);
        } else {
            drawCardFront(tx, 2, g_game.foundation[col][cnt - 1]);
        }
    }

    // 6. Tableau Columns 0..6 at (tx=2 + col*4, ty=7 + row)
    for (col = 0; col < 7; col++) {
        u8 tx = (u8)(2 + col * 4);
        u8 cnt = g_game.tableauCount[col];
        if (cnt == 0) {
            drawEmptySlot(tx, 7);
        } else {
            for (row = 0; row < cnt; row++) {
                u8 ty = (u8)(7 + row);
                if (ty > 24) ty = 24;
                Card c = g_game.tableau[col][row];
                if (c.faceUp) {
                    drawCardFront(tx, ty, c);
                } else {
                    drawCardBack(tx, ty);
                }
            }
        }
    }

    // Win Banner overlay
    if (g_game.state == STATE_WIN) {
        drawText(7, 13, "PARABENS! VOCE VENCEU!");
        drawText(7, 15, "CLIQUE EM NOVO P/ JOGAR");
    }
}

// Render Title Screen into bg_map[]
static void renderTitleScreen(void) {
    u16 i;
    for (i = 0; i < 1024; i++) {
        bg_map[i] = ((i + (i >> 5)) & 0x07) == 0 ? 1 : 0;
    }

    // Decorative sample cards on title screen
    Card c1 = {3, 1, 1};  // Ace of Spades
    Card c2 = {2, 13, 1}; // King of Hearts
    Card c3 = {1, 12, 1}; // Queen of Diamonds
    Card c4 = {0, 11, 1}; // Jack of Clubs
    drawCardFront(7,  4, c1);
    drawCardFront(11, 4, c2);
    drawCardFront(15, 4, c3);
    drawCardFront(19, 4, c4);

    drawText(9, 10, "PACIENCIA SNES");
    drawText(6, 12, "EDICAO MARIO PAINT MOUSE");

    drawText(8, 16, "MODO INICIANTE - 1 CARTA");
    drawText(8, 19, "MODO CLASSICO  - 3 CARTAS");

    drawText(4, 24, g_mouse.connected ? "SNES MOUSE DETECTADO!" : "USE MOUSE OU CONTROLE P1");
    drawText(4, 22, "START: INICIAR (1 CARTA)");
    drawText(4, 26, "BOTAO DIR: VELOCIDADE MOUSE");
}

// Update OAM sprites:
// Sprite 0 (16x16): Mario Paint Hand Cursor (Tile 0 = Open Hand, Tile 2 = Grabbing Hand)
// Sprite 1 (16x16): Gold Selection Frame around active card
static void updateSprites(void) {
    // Cursor hot-spot offset so fingertip matches (g_mouse.x, g_mouse.y)
    s16 cx = g_mouse.x - 4;
    s16 cy = g_mouse.y - 1;
    if (cx < 0) cx = 0;
    if (cy < 0) cy = 0;

    u8 handTile = (g_mouse.left_held || g_game.sel.active) ? 2 : 0;
    oamSet(0, (u16)cx, (u16)cy, 3, 0, 0, handTile, 0);
    oamSetEx(0, OBJ_SMALL, OBJ_SHOW);

    // Selection highlight bracket on active card
    if (g_game.state == STATE_PLAY && g_game.sel.active) {
        u16 sx = 0, sy = 0;
        if (g_game.sel.zone == ZONE_WASTE) {
            u8 visIdx = 0;
            if (g_game.drawCount == MODE_DRAW_3 && g_game.wasteCount >= 3) visIdx = 2;
            else if (g_game.drawCount == MODE_DRAW_3 && g_game.wasteCount == 2) visIdx = 1;
            sx = (u16)((6 + visIdx * 2) * 8 + 4);
            sy = 2 * 8 + 8;
        } else if (g_game.sel.zone == ZONE_FOUNDATION) {
            sx = (u16)((14 + g_game.sel.col * 4) * 8 + 4);
            sy = 2 * 8 + 8;
        } else if (g_game.sel.zone == ZONE_TABLEAU) {
            u8 ty = (u8)(7 + g_game.sel.index);
            if (ty > 24) ty = 24;
            sx = (u16)((2 + g_game.sel.col * 4) * 8 + 4);
            sy = (u16)(ty * 8 + 4);
        }
        oamSet(4, sx, sy, 2, 0, 0, 4, 0);
        oamSetEx(4, OBJ_SMALL, OBJ_SHOW);
    } else {
        oamSetEx(4, OBJ_SMALL, OBJ_HIDE);
    }
}

int main(void) {
    // Initialize SNES hardware & SPC700 audio driver
    consoleInit();
    soundInit();

    // Load BG1 4bpp tileset and palette into VRAM ($0000)
    bgInitTileSet(0, &tileset_til, &tileset_pal, 0,
                  (&tileset_til_end - &tileset_til),
                  (&tileset_pal_end - &tileset_pal),
                  BG_16COLORS, 0x0000);

    // Load Sprite 4bpp tileset and palette into VRAM ($4000)
    oamInitGfxSet(&sprites_til, (&sprites_til_end - &sprites_til),
                  &sprites_pal, (&sprites_pal_end - &sprites_pal),
                  0, 0x4000, OBJ_SIZE16_L32);

    // Configure Mode 1 with BG1 tilemap at VRAM $3000
    bgSetMapPtr(0, 0x3000, SC_32x32);
    setMode(BG_MODE1, 0);
    bgSetEnable(0);
    bgSetDisable(1);
    bgSetDisable(2);

    pmInit();
    g_game.state = STATE_TITLE;
    g_game.needsRedraw = 1;

    setScreenOn();

    while (1) {
        frame_counter++;
        pmUpdate();

        // Right-click cycles SNES Mouse speed (Slow / Medium / Fast)
        if (g_mouse.right_pressed && g_mouse.connected) {
            pmCycleSensitivity();
            soundPlay(SFX_CLICK);
        }

        if (g_game.state == STATE_TITLE) {
            // Redesenha o titulo apenas quando o status de deteccao do mouse muda
            if (g_mouse.connected != title_mouse_state) {
                title_mouse_state = g_mouse.connected;
                g_game.needsRedraw = 1;
            }
            if (padsDown(0) & KEY_START) {
                rngSeed((u16)(frame_counter ^ 0x5A5A));
                soundPlay(SFX_CARD);
                gameInit(MODE_DRAW_1);
            } else if (g_mouse.left_pressed) {
                // Seed PRNG with exact frame & cursor position when player clicks!
                rngSeed((u16)(frame_counter ^ (g_mouse.x << 8) ^ g_mouse.y));
                soundPlay(SFX_CARD);
                if (g_mouse.y >= 144 && g_mouse.y <= 164) {
                    gameInit(MODE_DRAW_3); // Modo Classico (3 cartas)
                } else {
                    gameInit(MODE_DRAW_1); // Modo Iniciante (1 carta)
                }
            }
        } else if (g_game.state == STATE_PLAY) {
            if (g_mouse.left_pressed) {
                gameHandleClick(g_mouse.x, g_mouse.y, g_mouse.double_clicked);
            }
        } else if (g_game.state == STATE_WIN) {
            if (g_mouse.left_pressed) {
                soundPlay(SFX_CARD);
                gameInit(g_game.drawCount);
            }
        }

        updateSprites();
        soundUpdate();

        // Renderiza o tilemap ANTES do VBlank (e lento demais para caber nele)
        if (g_game.needsRedraw) {
            if (g_game.state == STATE_TITLE) {
                renderTitleScreen();
            } else {
                renderBoard();
            }
        }

        WaitForVBlank();

        // DMA do tilemap logo no inicio do VBlank
        if (g_game.needsRedraw) {
            dmaCopyVram((u8*)bg_map, 0x3000, sizeof(bg_map));
            g_game.needsRedraw = 0;
        }
    }

    return 0;
}

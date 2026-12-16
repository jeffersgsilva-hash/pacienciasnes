#include <snes.h>
#include "mouse.h"
#include "solitaire.h"
#include "sound.h"
#include "cardgfx.h"   // gerado por tools/gen_gfx.py

extern char tileset_til, tileset_til_end;
extern char tileset_pal, tileset_pal_end;
extern char sprites_til, sprites_til_end;
extern char sprites_pal, sprites_pal_end;

extern char splash_til, splash_til_end;
extern char splash_pal, splash_pal_end;
extern char splash_map, splash_map_end;

// VRAM (em words): tiles do BG1 em $0000, tiles dos sprites em $4000, tilemap do BG1 em $7000
#define VRAM_BG_TILES  0x0000
#define VRAM_OBJ_TILES 0x4000
#define VRAM_BG_MAP    0x7000

#define DBG_ROW 27      // ultima linha visivel (224 px = 28 linhas de tiles)

// Tilemap 32x32 em WRAM (copiado por DMA para a VRAM durante o VBlank)
static u16 bg_map[1024];
static u16 frame_counter = 0;
static u16 splash_timer = 0;
static u8 title_mouse_state = 0xFF;
static u8 title_selected_mode = MODE_DRAW_1;
static u8 dbg_dirty = 0;

static void setTile(u8 tx, u8 ty, u16 tileIdx) {
    if (tx < 32 && ty < 32) {
        bg_map[(u16)ty * 32 + tx] = tileIdx;
    }
}

// Texto ASCII (32..95) usando a fonte do tileset
static void drawText(u8 tx, u8 ty, const char *str) {
    while (*str) {
        char ch = *str++;
        if (ch >= 32 && ch < 96) {
            setTile(tx++, ty, (u16)(TILE_FONT + (ch - 32)));
        } else {
            setTile(tx++, ty, TILE_FONT);
        }
    }
}

// Texto centralizado na tela (32 colunas)
static void drawTextCenter(u8 ty, const char *str) {
    u8 len = 0;
    while (str[len]) len++;
    drawText((u8)((32 - len) >> 1), ty, str);
}

static void drawDec(u8 tx, u8 ty, u16 val, u8 digits) {
    u8 i;
    for (i = 0; i < digits; i++) {
        setTile((u8)(tx + digits - 1 - i), ty, (u16)(TILE_FONT + 16 + (val % 10)));   // '0' = ASCII 48
        val = val / 10;
    }
}

static void drawHex(u8 tx, u8 ty, u16 val) {
    u8 i, d;
    for (i = 0; i < 4; i++) {
        d = (u8)((val >> ((3 - i) * 4)) & 0x0F);
        if (d < 10) setTile((u8)(tx + i), ty, (u16)(TILE_FONT + 16 + d));
        else        setTile((u8)(tx + i), ty, (u16)(TILE_FONT + 33 + (d - 10)));       // 'A' = ASCII 65
    }
}

// Mesa de feltro verde com textura sutil
static void fillTable(void) {
    u16 i;
    for (i = 0; i < 1024; i++) {
        bg_map[i] = ((i + (i >> 5)) & 0x07) == 0 ? TILE_TEX : 0;
    }
}

// Desenha um bloco de 4x5 tiles (carta, verso ou espaco vazio)
static void drawCardMap(u8 tx, u8 ty, const u16 *map, u8 pal) {
    u8 r, c;
    u16 palBits = (u16)pal << 10;
    for (r = 0; r < CARD_TH; r++) {
        for (c = 0; c < CARD_TW; c++) {
            setTile((u8)(tx + c), (u8)(ty + r), map[r * CARD_TW + c] | palBits);
        }
    }
}

static void drawCardFront(u8 tx, u8 ty, Card card, u8 selected) {
    u8 idx = (u8)(card.suit * 13 + (card.value - 1));
    drawCardMap(tx, ty, &card_map[idx][0], selected ? PAL_SELECTED : 0);
}

static void drawCardBack(u8 tx, u8 ty) {
    drawCardMap(tx, ty, &back_map[0], 0);
}

static void drawEmptySlot(u8 tx, u8 ty) {
    drawCardMap(tx, ty, &slot_map[0], 0);
}

// Carrega o tileset principal do jogo + paletas na VRAM (usado ao sair da Splash Screen)
static void loadGameGraphics(void) {
    u8 i;
    setScreenOff();
    bgInitTileSet(0, &tileset_til, &tileset_pal, 0,
                  (&tileset_til_end - &tileset_til),
                  (&tileset_pal_end - &tileset_pal),
                  BG_16COLORS, VRAM_BG_TILES);
    for (i = 0; i < 16; i++) {
        setPaletteColor(16 + i, pal_selected[i]);
    }
    bgSetMapPtr(0, VRAM_BG_MAP, SC_32x32);
    setScreenOn();
    setFadeEffect(FADE_IN);
}

// Carrega a arte de apresentacao (Ferry Boat F/B Sao Miguel) na VRAM
static void loadSplashGraphics(void) {
    setScreenOff();
    bgInitTileSet(0, &splash_til, &splash_pal, 0,
                  (&splash_til_end - &splash_til),
                  (&splash_pal_end - &splash_pal),
                  BG_16COLORS, VRAM_BG_TILES);
    bgInitMapSet(0, &splash_map, (&splash_map_end - &splash_map),
                 SC_32x32, VRAM_BG_MAP);
    setScreenOn();
    setFadeEffect(FADE_IN);
}

// Linha de diagnostico (so na tela inicial): prova que o loop principal roda e mostra o mouse
static void drawDebugRow(void) {
    u8 i;
    for (i = 0; i < 32; i++) setTile(i, DBG_ROW, 0);
    drawText(0, DBG_ROW, "F");
    drawDec(1, DBG_ROW, frame_counter, 5);
    drawText(7, DBG_ROW, "X");
    drawDec(8, DBG_ROW, (u16)g_mouse.x, 3);
    drawText(12, DBG_ROW, "Y");
    drawDec(13, DBG_ROW, (u16)g_mouse.y, 3);
    drawText(17, DBG_ROW, "L");
    drawDec(18, DBG_ROW, g_mouse.left_held, 1);
    drawText(20, DBG_ROW, "M");
    drawDec(21, DBG_ROW, g_mouse.connected ? (u16)(g_mouse.port + 1) : 0, 1);
    drawText(23, DBG_ROW, "P");
    drawHex(24, DBG_ROW, padsCurrent(0));
}

// Renderiza o tabuleiro completo em bg_map[]
static void renderBoard(void) {
    u16 i;
    u8 col, row;
    u8 sel = g_game.sel.active;

    fillTable();

    // Barra superior (linha 0)
    drawText(1, 0, "PTS:");
    drawDec(5, 0, g_game.score > 999 ? 999 : g_game.score, 3);
    drawText(9, 0, "MOV:");
    drawDec(13, 0, g_game.moves > 999 ? 999 : g_game.moves, 3);
    drawText(22, 0, "NOVO");
    drawText(27, 0, (g_game.drawCount == MODE_DRAW_1) ? "M:1" : "M:3");

    // Monte (coluna 0) na linha de tiles 1
    if (g_game.stockCount > 0) drawCardBack(2, 1);
    else                       drawEmptySlot(2, 1);

    // Descarte (colunas 1..2): em modo 3 cartas mostra ate 3 em leque
    if (g_game.wasteCount == 0) {
        drawEmptySlot(6, 1);
    } else {
        u8 showCount = (g_game.drawCount == MODE_DRAW_3) ? 3 : 1;
        u8 startIdx;
        if (showCount > g_game.wasteCount) showCount = g_game.wasteCount;
        startIdx = g_game.wasteCount - showCount;
        for (i = 0; i < showCount; i++) {
            u8 top = (i == (u16)(showCount - 1)) ? 1 : 0;
            drawCardFront((u8)(6 + i * 2), 1, g_game.waste[startIdx + i],
                          (sel && top && g_game.sel.zone == ZONE_WASTE) ? 1 : 0);
        }
    }

    // Fundacoes 0..3 (colunas 3..6)
    for (col = 0; col < 4; col++) {
        u8 tx = (u8)(14 + col * 4);
        u8 cnt = g_game.foundationCount[col];
        if (cnt == 0) {
            drawEmptySlot(tx, 1);
        } else {
            drawCardFront(tx, 1, g_game.foundation[col][cnt - 1],
                          (sel && g_game.sel.zone == ZONE_FOUNDATION && g_game.sel.col == col) ? 1 : 0);
        }
    }

    // Colunas do tableau 0..6: cada carta desce 1 linha de tile (8 px)
    for (col = 0; col < 7; col++) {
        u8 tx = (u8)(2 + col * 4);
        u8 cnt = g_game.tableauCount[col];
        if (cnt == 0) {
            drawEmptySlot(tx, 7);
        } else {
            for (row = 0; row < cnt; row++) {
                Card c = g_game.tableau[col][row];
                u8 ty = (u8)(7 + row);
                if (c.faceUp) {
                    u8 s = (sel && g_game.sel.zone == ZONE_TABLEAU && g_game.sel.col == col &&
                            row >= g_game.sel.index) ? 1 : 0;
                    drawCardFront(tx, ty, c, s);
                } else {
                    drawCardBack(tx, ty);
                }
            }
        }
    }

    // Faixa de vitoria
    if (g_game.state == STATE_WIN) {
        for (i = 11 * 32; i < 17 * 32; i++) bg_map[i] = 0;
        drawTextCenter(12, "PARABENS! VOCE VENCEU!");
        drawTextCenter(14, "NOVA PARTIDA EM INSTANTES...");
    }
}

// Tela inicial estilo SNES (com animacao sutil nas cartas e texto piscando)
static void renderTitleScreen(void) {
    Card c1 = {3, 1, 1};   // As de Espadas
    Card c2 = {2, 13, 1};  // Rei de Copas
    Card c3 = {1, 12, 1};  // Dama de Ouros
    Card c4 = {0, 11, 1};  // Valete de Paus
    u8 phase = (u8)((frame_counter >> 4) & 3);

    fillTable();

    // Cartas no topo com destaque alternado tipo abertura classica
    drawCardFront(6,  2, c1, (phase == 0) ? 1 : 0);
    drawCardFront(11, 2, c2, (phase == 1) ? 1 : 0);
    drawCardFront(16, 2, c3, (phase == 2) ? 1 : 0);
    drawCardFront(21, 2, c4, (phase == 3) ? 1 : 0);

    drawTextCenter(8,  "*** PACIENCIA SNES ***");
    drawTextCenter(10, "EDICAO ESPECIAL 16-BIT");

    // Seletor de modo com seta indicando a opcao atual
    if (title_selected_mode == MODE_DRAW_1) {
        drawTextCenter(13, "> MODO FACIL - 1 CARTA <");
        drawTextCenter(15, "  MODO CLASSICO - 3 CARTAS");
    } else {
        drawTextCenter(13, "  MODO FACIL - 1 CARTA");
        drawTextCenter(15, "> MODO CLASSICO - 3 CARTAS <");
    }

    // Texto piscando estilo Zelda / Super Mario World
    if ((frame_counter & 0x20) == 0) {
        drawTextCenter(18, "PRESSIONE START OU CLIQUE");
    }

    drawTextCenter(21, g_mouse.connected ? "SNES MOUSE DETECTADO!" : "USE MOUSE OU CONTROLE P1");
    drawTextCenter(23, "BOTAO DIR: VELOCIDADE MOUSE");

    drawDebugRow();
}

// Cursor: sprite 0 (16x16) = mao do Mario Paint (oculto durante a Splash Screen)
static void updateSprites(void) {
    s16 cx = g_mouse.x - 4;
    s16 cy = g_mouse.y - 1;
    u8 handTile;

    if (g_game.state == STATE_SPLASH) {
        oamSetEx(0, OBJ_SMALL, OBJ_HIDE);
        return;
    }

    if (cx < 0) cx = 0;
    if (cy < 0) cy = 0;

    handTile = (g_mouse.left_held || g_game.sel.active) ? 2 : 0;
    oamSet(0, (u16)cx, (u16)cy, 3, 0, 0, handTile, 0);
    oamSetEx(0, OBJ_SMALL, OBJ_SHOW);
}

int main(void) {
    consoleInit();
    soundInit();

    // Sprites (carregados uma unica vez na VRAM $4000)
    oamInitGfxSet(&sprites_til, (&sprites_til_end - &sprites_til),
                  &sprites_pal, (&sprites_pal_end - &sprites_pal),
                  0, VRAM_OBJ_TILES, OBJ_SIZE16_L32);

    setMode(BG_MODE1, 0);
    bgSetEnable(0);
    bgSetDisable(1);
    bgSetDisable(2);

    pmInit();

    // Inicia na Splash Screen com a arte pixelada do Ferry Boat
    g_game.state = STATE_SPLASH;
    splash_timer = 0;
    loadSplashGraphics();

    while (1) {
        u16 padTrig = padsDown(0) | padsDown(1);
        frame_counter++;
        pmUpdate();

        // Botao direito do mouse alterna a velocidade
        if (g_mouse.right_pressed && g_mouse.connected) {
            pmCycleSensitivity();
            soundPlay(SFX_CLICK);
        }

        if (g_game.state == STATE_SPLASH) {
            splash_timer++;
            // Sai da Splash Screen apos ~3.5 segundos (210 frames) ou ao apertar Start/A/Clique
            if (splash_timer >= 210 || (padTrig & (KEY_START | KEY_A)) || g_mouse.left_pressed) {
                setFadeEffect(FADE_OUT);
                soundPlay(SFX_CLICK);
                loadGameGraphics();
                g_game.state = STATE_TITLE;
                g_game.needsRedraw = 1;
                soundBgmStart();
            }
        } else if (g_game.state == STATE_TITLE) {
            if (g_mouse.connected != title_mouse_state) {
                title_mouse_state = g_mouse.connected;
                g_game.needsRedraw = 1;
            }

            // Direcional cima/baixo alterna entre 1 Carta e 3 Cartas no controle
            if (padTrig & (KEY_UP | KEY_DOWN | KEY_SELECT)) {
                title_selected_mode = (title_selected_mode == MODE_DRAW_1) ? MODE_DRAW_3 : MODE_DRAW_1;
                soundPlay(SFX_CLICK);
                g_game.needsRedraw = 1;
            }

            // Animacao das cartas e texto piscando a cada 16 frames
            if ((frame_counter & 0x0F) == 0) {
                g_game.needsRedraw = 1;
            }

            if (padTrig & (KEY_START | KEY_A)) {
                setFadeEffect(FADE_OUT);
                rngSeed((u16)(frame_counter ^ 0x5A5A));
                soundPlay(SFX_CARD);
                gameInit(title_selected_mode);
                setFadeEffect(FADE_IN);
            } else if (g_mouse.left_pressed) {
                rngSeed((u16)(frame_counter ^ (g_mouse.x << 8) ^ g_mouse.y));
                soundPlay(SFX_CARD);
                if (g_mouse.y >= 116 && g_mouse.y <= 132) {
                    setFadeEffect(FADE_OUT);
                    gameInit(MODE_DRAW_3);   // Modo Classico (3 cartas)
                    setFadeEffect(FADE_IN);
                } else {
                    setFadeEffect(FADE_OUT);
                    gameInit(MODE_DRAW_1);   // Modo Facil (1 carta)
                    setFadeEffect(FADE_IN);
                }
            } else if ((frame_counter & 3) == 0) {
                dbg_dirty = 1;               // atualiza a linha de diagnostico
            }
        } else if (g_game.state == STATE_PLAY) {
            if (g_mouse.left_pressed) {
                gameHandleClick(g_mouse.x, g_mouse.y, g_mouse.double_clicked);
                g_game.needsRedraw = 1;   // selecao tambem e desenhada no tilemap
            }
            // Garante checagem continua de vitoria
            gameCheckWin();
        } else if (g_game.state == STATE_WIN) {
            soundBgmStop();
            // Conta o timer de auto-reinicio e aceita clique para reiniciar na hora
            if (g_mouse.left_pressed || (padTrig & (KEY_START | KEY_A))) {
                soundPlay(SFX_CARD);
                gameInit(g_game.drawCount);
            } else {
                gameCheckWin();
            }
        }

        updateSprites();
        soundUpdate();

        // Renderiza o tilemap ANTES do VBlank (nao renderiza na Splash, que usa splash_map fixo)
        if (g_game.state != STATE_SPLASH) {
            if (g_game.needsRedraw) {
                if (g_game.state == STATE_TITLE) renderTitleScreen();
                else                             renderBoard();
                dbg_dirty = 0;
            } else if (dbg_dirty && g_game.state == STATE_TITLE) {
                drawDebugRow();
            }
        }

        WaitForVBlank();

        // DMA no inicio do VBlank
        if (g_game.state != STATE_SPLASH) {
            if (g_game.needsRedraw) {
                dmaCopyVram((u8*)bg_map, VRAM_BG_MAP, sizeof(bg_map));
                g_game.needsRedraw = 0;
            } else if (dbg_dirty && g_game.state == STATE_TITLE) {
                dmaCopyVram((u8*)&bg_map[DBG_ROW * 32], VRAM_BG_MAP + DBG_ROW * 32, 64);
                dbg_dirty = 0;
            }
        }
    }

    return 0;
}

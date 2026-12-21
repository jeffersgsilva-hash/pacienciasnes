#include <snes.h>
#include "mouse.h"
#include "solitaire.h"
#include "sound.h"
#include "cardgfx.h"   // gerado por tools/gen_gfx.py

extern char tileset_til, tileset_til_end;
extern char tileset_pal, tileset_pal_end;
extern char sprites_til, sprites_til_end;
extern char sprites_pal, sprites_pal_end;

// VRAM (em words): tiles do BG1 em $0000, tiles dos sprites em $4000, tilemap do BG1 em $7000
#define VRAM_BG_TILES  0x0000
#define VRAM_OBJ_TILES 0x4000
#define VRAM_BG_MAP    0x7000
#define VRAM_DRAG_MAP  0x7400   // BG2: camada das cartas arrastadas (rola pixel a pixel)


// Tilemap 32x32 em WRAM (copiado por DMA para a VRAM durante o VBlank)
static u16 bg_map[1024];
static u16 frame_counter = 0;

// Tela de vitoria: fanfarra + novo jogo automatico
#define WIN_FANFARE_FRAME 12
#define WIN_AUTO_FRAMES   420   // 7 segundos
static u16 win_timer = 0;
static u8 prev_state = 0xFF;

// Estado do arrastar e soltar
static u16 drag_map[1024];          // tilemap do BG2 (cartas arrastadas)
static u8 drag_pending = 0;         // botao apertado sobre uma carta, ainda sem mover
static u8 dragging = 0;
static u8 drag_dbl = 0;
static s16 press_x, press_y;        // onde o botao foi apertado
static s16 grab_x, grab_y;          // distancia do cursor ao canto da carta
static s16 d_ox, d_oy;
static u8 d_zone, d_col, d_idx, d_n;

// Escreve n cores seguidas na CGRAM (setPaletteColor da lib e uma macro de 3 comandos:
// dentro de um "for" sem chaves so o primeiro comando repetia, por isso a paleta ficava preta)
static void loadPal(u8 first, const u16 *src, u8 n) {
    u8 k;
    REG_CGADD = first;
    for (k = 0; k < n; k++) {
        *CGRAM_PALETTE = (u8)(src[k] & 0xFF);
        *CGRAM_PALETTE = (u8)(src[k] >> 8);
    }
}

static u16 tmp_pal[8];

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

// Desenha um bloco de 4x5 tiles (carta, verso ou espaco vazio) em um tilemap qualquer
static void drawCardMapTo(u16 *dst, u8 tx, u8 ty, const u16 *map, u16 palBits) {
    u8 r, c;
    for (r = 0; r < CARD_TH; r++) {
        for (c = 0; c < CARD_TW; c++) {
            if ((u8)(tx + c) < 32 && (u8)(ty + r) < 32) {
                dst[(u16)(ty + r) * 32 + tx + c] = map[r * CARD_TW + c] | palBits;
            }
        }
    }
}

static void drawCardMap(u8 tx, u8 ty, const u16 *map, u8 pal) {
    drawCardMapTo(bg_map, tx, ty, map, (u16)pal << 10);
}

static void drawCardFront(u8 tx, u8 ty, Card card, u8 selected) {
    u8 idx = (u8)(card.suit * 13 + (card.value - 1));
    drawCardMap(tx, ty, &card_map[idx][0], selected ? PAL_SELECTED : 0);
}

static u8 back_color = 0;          // 0..NUM_BACKS-1

static void drawCardBack(u8 tx, u8 ty) {
    drawCardMap(tx, ty, &back_map[0], (u8)(PAL_BACK0 + back_color));
}

static void drawEmptySlot(u8 tx, u8 ty) {
    drawCardMap(tx, ty, &slot_map[0], 0);
}

// Renderiza o tabuleiro completo em bg_map[]
static void renderBoard(void) {
    u16 i;
    u8 col, row;
    u8 sel = (g_game.sel.active && !dragging) ? 1 : 0;
    u8 wcnt = g_game.wasteCount;

    if (dragging && d_zone == ZONE_WASTE) wcnt--;

    fillTable();

    // Barra superior (linha 0)
    drawText(17, 0, "MENU");
    drawText(22, 0, "NOVO");
    drawText(27, 0, (g_game.drawCount == MODE_DRAW_1) ? "M:1" : "M:3");

    // Monte (coluna 0) na linha de tiles 1
    if (g_game.stockCount > 0) drawCardBack(2, 1);
    else                       drawEmptySlot(2, 1);

    // Descarte (colunas 1..2): em modo 3 cartas mostra ate 3 em leque
    if (wcnt == 0) {
        drawEmptySlot(6, 1);
    } else {
        u8 showCount = (g_game.drawCount == MODE_DRAW_3) ? 3 : 1;
        u8 startIdx;
        if (showCount > wcnt) showCount = wcnt;
        startIdx = wcnt - showCount;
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
        if (dragging && d_zone == ZONE_FOUNDATION && d_col == col) cnt--;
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
        if (dragging && d_zone == ZONE_TABLEAU && d_col == col) cnt = d_idx;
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
        char msg[28];
        u8 secs = (u8)((WIN_AUTO_FRAMES - win_timer) / 60 + 1);
        for (i = 11 * 32; i < 17 * 32; i++) bg_map[i] = 0;
        drawTextCenter(12, "PARABENS! VOCE VENCEU!");
        msg[0]='N'; msg[1]='O'; msg[2]='V'; msg[3]='O'; msg[4]=' '; msg[5]='J'; msg[6]='O'; msg[7]='G'; msg[8]='O';
        msg[9]=' '; msg[10]='E'; msg[11]='M'; msg[12]=' '; msg[13]=(char)('0' + (secs % 10)); msg[14]=' ';
        msg[15]='S'; msg[16]=0;
        drawTextCenter(14, msg);
        drawTextCenter(16, "OU CLIQUE PARA JOGAR");
    }
}

// ============================================================================
//  Interface: abertura animada, menu principal, como jogar, opcoes
// ============================================================================
#define UI_NONE    0     // jogando
#define UI_INTRO   1
#define UI_MAIN    2
#define UI_HOWTO   3
#define UI_OPTIONS 4

#define IT_CONT 0
#define IT_P1   1
#define IT_P3   2
#define IT_HOW  3
#define IT_OPT  4

#define MENU_ROW0 16      // primeira linha de itens do menu (passo 2)
#define OPT_ROW0  6
#define OPT_COUNT 6

#define BG2_OFF   0
#define BG2_TITLE 1
#define BG2_DRAG  2

static u8 ui_mode = UI_INTRO;
static u8 ui_sel = 0, opt_sel = 0, howto_page = 0;
static u8 menu_ids[5];
static u8 menu_cnt = 0;
static u8 opt_mouse = MOUSE_MEDIUM;
static u16 pad_dn = 0;
static s16 last_mx = 0, last_my = 0;

static u16 intro_t = 0;
static s16 let_y[TITLE_N];
static s16 let_v[TITLE_N];
static u8 let_st[TITLE_N];          // 0 aguardando, 1 caindo, 2 quicando, 3 pousada
static u8 intro_cards = 0;
static u8 intro_landed_t = 0;       // frames desde que a ultima letra pousou
static u8 flash_t = 0;
static u8 shimmer = 0;

static u8 bg2_mode = BG2_OFF;
static u8 bg2_map_dirty = 0;
static u8 bg2_state_dirty = 0;
static u8 pal_req = 0;              // 1 = paleta 1 vira a do logotipo, 2 = volta a das cartas selecionadas

static void setBg2(u8 mode) {
    if (bg2_mode != mode) {
        bg2_mode = mode;
        bg2_state_dirty = 1;
    }
}

static const char *backName(u8 k) {
    switch (k) {
        case 0:  return "AZUL";
        case 1:  return "VERMELHO";
        case 2:  return "VERDE";
        case 3:  return "ROXO";
        case 4:  return "PRETO";
        default: return "LARANJA";
    }
}


// ---- temas da mesa: cor de fundo (CGRAM 0), textura (1) e contorno dos espacos (9) ----
#define RGB555(r,g,b) ((u16)((((b) >> 3) << 10) | (((g) >> 3) << 5) | ((r) >> 3)))
#define NUM_THEMES 5
static const u16 theme_col[NUM_THEMES][3] = {
    { RGB555(11,93,42),  RGB555(15,110,51),  RGB555(30,138,68)  },   // verde
    { RGB555(12,52,102), RGB555(18,66,122),  RGB555(46,116,184) },   // azul
    { RGB555(92,18,38),  RGB555(108,26,48),  RGB555(172,62,88)  },   // vinho
    { RGB555(94,58,30),  RGB555(108,68,36),  RGB555(164,114,66) },   // madeira
    { RGB555(28,30,38),  RGB555(38,40,50),   RGB555(84,88,108)  }    // grafite
};
static u8 theme = 0;
static u8 theme_dirty = 0;
static u16 theme_pal[10];

static const char *themeName(u8 k) {
    switch (k) {
        case 0:  return "VERDE";
        case 1:  return "AZUL";
        case 2:  return "VINHO";
        case 3:  return "MADEIRA";
        default: return "GRAFITE";
    }
}

static const char *musicName(u8 k) {
    switch (k) {
        case 0:  return "DESLIGADA";
        case 1:  return "BLUES DE BAR";
        case 2:  return "BOSSA DE BAR";
        case 3:  return "BALADA SUAVE";
        case 4:  return "SWING NOTURNO";
        case 5:  return "VALSA DE SALAO";
        default: return "ALEATORIA";
    }
}

static void applyThemePalette(void) {   // chamar so no VBlank / tela apagada
    u8 k;
    for (k = 0; k < 10; k++) theme_pal[k] = pal_back[0][k];
    theme_pal[0] = theme_col[theme][0];
    theme_pal[1] = theme_col[theme][1];
    theme_pal[9] = theme_col[theme][2];
    loadPal(0, theme_pal, 10);
}

static const char *itemLabel(u8 id) {
    switch (id) {
        case IT_CONT: return "CONTINUAR";
        case IT_P1:   return "JOGAR 1 CARTA";
        case IT_P3:   return "JOGAR 3 CARTAS";
        case IT_HOW:  return "COMO JOGAR";
        default:      return "OPCOES";
    }
}

static const char *itemHint(u8 id) {
    switch (id) {
        case IT_CONT: return "VOLTAR PARA A PARTIDA";
        case IT_P1:   return "MODO INICIANTE: COMPRA 1";
        case IT_P3:   return "MODO CLASSICO: COMPRA 3";
        case IT_HOW:  return "REGRAS E CONTROLES";
        default:      return "MOUSE, VERSO E SOM";
    }
}

static void buildMenu(void) {
    menu_cnt = 0;
    if (g_game.state == STATE_PLAY) menu_ids[menu_cnt++] = IT_CONT;
    menu_ids[menu_cnt++] = IT_P1;
    menu_ids[menu_cnt++] = IT_P3;
    menu_ids[menu_cnt++] = IT_HOW;
    menu_ids[menu_cnt++] = IT_OPT;
}

// Letras do logotipo em drag_map (BG2). Linhas de tile 0..7; letra i na coluna 2+3i, linha final 3.
static void buildTitleMap(void) {
    u8 i, r, c;
    u16 k;
    for (k = 0; k < 1024; k++) drag_map[k] = 0;
    for (i = 0; i < TITLE_N; i++) {
        s16 off;
        if (let_st[i] == 0) continue;
        off = (s16)((let_y[i] + 84) / 8) - 10;
        for (r = 0; r < TITLE_TH; r++) {
            s16 row = 3 + off + r;
            if (row < 0 || row > 7) continue;
            for (c = 0; c < TITLE_TW; c++) {
                drag_map[(u16)row * 32 + 2 + i * 3 + c] =
                    title_map[i][r * TITLE_TW + c] | (1 << 10) | 0x2000;
            }
        }
    }
    bg2_map_dirty = 1;
}

static void drawSampleCards(u8 n) {
    Card c1 = {3, 1, 1};   // As de Espadas
    Card c2 = {2, 13, 1};  // Rei de Copas
    Card c3 = {1, 12, 1};  // Dama de Ouros
    Card c4 = {0, 11, 1};  // Valete de Paus
    if (n > 0) drawCardFront(6,  9, c1, 0);
    if (n > 1) drawCardFront(11, 9, c2, 0);
    if (n > 2) drawCardFront(16, 9, c3, 0);
    if (n > 3) drawCardFront(21, 9, c4, 0);
}

static void renderIntro(void) {
    fillTable();
    drawSampleCards(intro_cards);
    if (intro_landed_t > 6) drawTextCenter(8, "EDICAO MOUSE PARA SNES");
}

static void renderMainMenu(void) {
    u8 i;
    fillTable();
    drawTextCenter(8, "EDICAO MOUSE PARA SNES");
    drawSampleCards(4);
    for (i = 0; i < menu_cnt; i++) {
        drawText(9, (u8)(MENU_ROW0 + i * 2), itemLabel(menu_ids[i]));
    }
    setTile(6, (u8)(MENU_ROW0 + ui_sel * 2), (u16)(TILE_MARK + ((frame_counter >> 3) & 1)));
    drawTextCenter(26, itemHint(menu_ids[ui_sel]));
}

static void renderHowTo(void) {
    fillTable();
    if (howto_page == 0) {
        drawTextCenter(1, "COMO JOGAR 1/2");
        drawText(2, 4,  "OBJETIVO");
        drawText(2, 6,  "LEVE TODAS AS CARTAS PARA AS 4");
        drawText(2, 7,  "BASES (CANTO SUPERIOR DIREITO),");
        drawText(2, 8,  "DO A ATE O K, UM NAIPE EM CADA.");
        drawText(2, 11, "COLUNAS");
        drawText(2, 13, "MONTE EM ORDEM DECRESCENTE,");
        drawText(2, 14, "ALTERNANDO AS CORES: UM 6");
        drawText(2, 15, "VERMELHO VAI SOBRE UM 7 PRETO.");
        drawText(2, 16, "SO O REI PODE IR PARA UMA");
        drawText(2, 17, "COLUNA VAZIA.");
        drawText(2, 20, "MONTE");
        drawText(2, 22, "CLIQUE NO MONTE PARA COMPRAR.");
        drawText(2, 23, "O MODO DEFINE SE VEM 1 OU 3");
        drawText(2, 24, "CARTAS POR VEZ.");
    } else {
        drawTextCenter(1, "COMO JOGAR 2/2");
        drawText(2, 4,  "MOUSE");
        drawText(2, 6,  "ARRASTE A CARTA ATE O DESTINO");
        drawText(2, 7,  "OU CLIQUE NELA E DEPOIS NO");
        drawText(2, 8,  "LUGAR. DUPLO CLIQUE ENVIA A");
        drawText(2, 9,  "CARTA PARA A BASE.");
        drawText(2, 10, "BOTAO DIREITO: VELOCIDADE.");
        drawText(2, 13, "CONTROLE");
        drawText(2, 15, "SETAS MOVEM A MAO, A OU B");
        drawText(2, 16, "FAZ O CLIQUE (SEGURE PARA");
        drawText(2, 17, "ARRASTAR). R = MAIS RAPIDO.");
        drawText(2, 20, "MENU");
        drawText(2, 22, "START OU O BOTAO MENU NO TOPO");
        drawText(2, 23, "ABRE ESTE MENU DURANTE O JOGO.");
    }
    drawTextCenter(26, "CLIQUE/A: PROXIMA   B/DIR: VOLTAR");
}

static void drawOptValue(u8 row, const char *txt) {
    u8 len = 0;
    drawText(15, row, "<");
    drawText(17, row, txt);
    while (txt[len]) len++;
    drawText((u8)(18 + len), row, ">");
}

static void renderOptions(void) {
    Card k = {2, 13, 1};
    fillTable();
    drawTextCenter(3, "OPCOES");
    drawText(9,  OPT_ROW0,      "MOUSE");
    drawText(9,  OPT_ROW0 + 2,  "VERSO");
    drawText(9,  OPT_ROW0 + 4,  "MESA");
    drawText(9,  OPT_ROW0 + 6,  "EFEITOS");
    drawText(9,  OPT_ROW0 + 8,  "MUSICA");
    drawText(9,  OPT_ROW0 + 10, "VOLTAR");
    drawOptValue(OPT_ROW0, opt_mouse == MOUSE_SLOW ? "LENTA" : (opt_mouse == MOUSE_MEDIUM ? "MEDIA" : "RAPIDA"));
    drawOptValue(OPT_ROW0 + 2, backName(back_color));
    drawOptValue(OPT_ROW0 + 4, themeName(theme));
    drawOptValue(OPT_ROW0 + 6, soundGetEnabled() ? "LIGADO" : "DESLIGADO");
    drawOptValue(OPT_ROW0 + 8, musicName(soundMusicMode()));
    setTile(7, (u8)(OPT_ROW0 + opt_sel * 2), (u16)(TILE_MARK + ((frame_counter >> 3) & 1)));
    drawCardBack(11, 19);
    drawCardFront(17, 19, k, 0);
    drawTextCenter(24, g_mouse.connected ? "SETAS/CLIQUE: ESCOLHER E MUDAR" : "MOUSE NAO DETECTADO (USANDO P1)");
    drawTextCenter(26, "B OU BOTAO DIR: VOLTAR");
}

static void renderUi(void) {
    switch (ui_mode) {
        case UI_INTRO:   renderIntro(); break;
        case UI_MAIN:    renderMainMenu(); break;
        case UI_HOWTO:   renderHowTo(); break;
        default:         renderOptions(); break;
    }
}

// Qual item esta sob o cursor? (-1 = nenhum)
static s8 hitItem(u8 row0, u8 count, s16 mx, s16 my) {
    s16 rel;
    if (mx < 40 || mx > 216) return -1;
    rel = my - ((s16)row0 * 8 - 4);
    if (rel < 0) return -1;
    rel = rel / 16;
    if (rel >= count) return -1;
    return (s8)rel;
}

static void uiEnterMain(void) {
    ui_mode = UI_MAIN;
    buildMenu();
    ui_sel = 0;
    setBg2(BG2_TITLE);
    pal_req = 1;
    g_game.needsRedraw = 1;
}

static void uiOpenFromGame(void) {
    u8 i;
    // logotipo completo, sem animacao
    for (i = 0; i < TITLE_N; i++) { let_st[i] = 3; let_y[i] = 0; }
    buildTitleMap();
    uiEnterMain();
}

static void uiCloseToGame(void) {
    ui_mode = UI_NONE;
    setBg2(BG2_OFF);
    pal_req = 2;
    g_game.needsRedraw = 1;
}

static void uiStartGame(u8 mode) {
    rngSeed((u16)(frame_counter ^ (g_mouse.x << 8) ^ g_mouse.y));
    soundPlay(SFX_CARD);
    gameInit(mode);
    uiCloseToGame();
}

static void introFinish(void) {
    u8 i;
    for (i = 0; i < TITLE_N; i++) { let_st[i] = 3; let_y[i] = 0; }
    buildTitleMap();
    intro_cards = 4;
    uiEnterMain();
}

static void introStep(void) {
    u8 i, all = 1;
    intro_t++;
    for (i = 0; i < TITLE_N; i++) {
        if (intro_t < (u16)(6 * i + 4)) { all = 0; continue; }
        if (let_st[i] == 0) { let_st[i] = 1; let_y[i] = -72; let_v[i] = 0; }
        if (let_st[i] < 3) {
            let_v[i] += 3;
            let_y[i] += let_v[i];
            if (let_y[i] >= 0) {
                let_y[i] = 0;
                if (let_st[i] == 1) soundPlay(SFX_CLICK);
                if (let_v[i] > 6) { let_v[i] = -(let_v[i] / 3); let_st[i] = 2; }
                else              { let_v[i] = 0; let_st[i] = 3; }
            }
        }
        if (let_st[i] != 3) all = 0;
    }
    buildTitleMap();
    if (all) {
        if (intro_landed_t == 0) flash_t = 6;
        if (intro_landed_t < 250) intro_landed_t++;
        if (intro_landed_t > 6 && (intro_landed_t - 7) % 8 == 0 && intro_cards < 4) {
            intro_cards++;
            soundPlay(SFX_CARD);
        }
        if (intro_landed_t == 7) g_game.needsRedraw = 1;
        if (intro_cards >= 4 && intro_landed_t > 60) introFinish();
    }
    if (intro_landed_t > 6 && (intro_landed_t - 7) % 8 == 0) g_game.needsRedraw = 1;
}

static void uiUpdate(void) {
    u8 moved = (g_mouse.x != last_mx || g_mouse.y != last_my) ? 1 : 0;
    s8 h;
    u8 act = 0;
    last_mx = g_mouse.x;
    last_my = g_mouse.y;

    if (ui_mode == UI_INTRO) {
        if ((pad_dn & (KEY_START | KEY_A | KEY_B)) || g_mouse.left_pressed) introFinish();
        else introStep();
        return;
    }

    if ((frame_counter & 7) == 0) g_game.needsRedraw = 1;   // anima a esfera

    if (ui_mode == UI_MAIN) {
        if (pad_dn & KEY_UP)   { ui_sel = ui_sel ? ui_sel - 1 : menu_cnt - 1; soundPlay(SFX_CLICK); g_game.needsRedraw = 1; }
        if (pad_dn & KEY_DOWN) { ui_sel = (ui_sel + 1 >= menu_cnt) ? 0 : ui_sel + 1; soundPlay(SFX_CLICK); g_game.needsRedraw = 1; }
        if (moved) {
            h = hitItem(MENU_ROW0, menu_cnt, g_mouse.x, g_mouse.y);
            if (h >= 0 && h != ui_sel) { ui_sel = h; soundPlay(SFX_CLICK); g_game.needsRedraw = 1; }
        }
        if (pad_dn & (KEY_A | KEY_START)) act = 1;
        if (g_mouse.left_pressed) {
            h = hitItem(MENU_ROW0, menu_cnt, g_mouse.x, g_mouse.y);
            if (h >= 0) { ui_sel = h; act = 1; }
        }
        if ((pad_dn & KEY_B) && g_game.state == STATE_PLAY) { uiCloseToGame(); return; }
        if (act) {
            switch (menu_ids[ui_sel]) {
                case IT_CONT: uiCloseToGame(); break;
                case IT_P1:   uiStartGame(MODE_DRAW_1); break;
                case IT_P3:   uiStartGame(MODE_DRAW_3); break;
                case IT_HOW:
                    ui_mode = UI_HOWTO; howto_page = 0; setBg2(BG2_OFF);
                    soundPlay(SFX_CLICK); g_game.needsRedraw = 1; break;
                default:
                    ui_mode = UI_OPTIONS; opt_sel = 0; opt_mouse = g_mouse.sensitivity; setBg2(BG2_OFF);
                    soundPlay(SFX_CLICK); g_game.needsRedraw = 1; break;
            }
        }
    } else if (ui_mode == UI_HOWTO) {
        if ((pad_dn & (KEY_A | KEY_START | KEY_RIGHT)) || g_mouse.left_pressed) {
            soundPlay(SFX_CLICK);
            if (howto_page == 0) howto_page = 1;
            else { uiEnterMain(); ui_sel = 3 - (menu_cnt == 4 ? 1 : 0); }
            g_game.needsRedraw = 1;
        } else if ((pad_dn & KEY_LEFT) && howto_page == 1) {
            howto_page = 0; soundPlay(SFX_CLICK); g_game.needsRedraw = 1;
        } else if ((pad_dn & KEY_B) || g_mouse.right_pressed) {
            soundPlay(SFX_CLICK); uiEnterMain(); ui_sel = 3 - (menu_cnt == 4 ? 1 : 0);
        }
    } else {   // UI_OPTIONS
        s8 dir = 0;
        if (pad_dn & KEY_UP)   { opt_sel = opt_sel ? opt_sel - 1 : OPT_COUNT - 1; soundPlay(SFX_CLICK); g_game.needsRedraw = 1; }
        if (pad_dn & KEY_DOWN) { opt_sel = (opt_sel >= OPT_COUNT - 1) ? 0 : opt_sel + 1; soundPlay(SFX_CLICK); g_game.needsRedraw = 1; }
        if (moved) {
            h = hitItem(OPT_ROW0, OPT_COUNT, g_mouse.x, g_mouse.y);
            if (h >= 0 && h != opt_sel) { opt_sel = h; g_game.needsRedraw = 1; }
        }
        if (pad_dn & KEY_LEFT)  dir = -1;
        if (pad_dn & KEY_RIGHT) dir = 1;
        if (pad_dn & (KEY_A | KEY_START)) dir = 1;
        if (g_mouse.left_pressed) {
            h = hitItem(OPT_ROW0, OPT_COUNT, g_mouse.x, g_mouse.y);
            if (h >= 0) { opt_sel = h; dir = (g_mouse.x < 15 * 8 + 40) ? -1 : 1; }
        }
        if ((pad_dn & KEY_B) || g_mouse.right_pressed) { soundPlay(SFX_CLICK); uiEnterMain(); ui_sel = menu_cnt - 1; return; }
        if (dir != 0) {
            if (opt_sel == 0) {
                opt_mouse = (u8)((opt_mouse + 3 + dir) % 3);
                mouseSetSensitivity((u16)(g_mouse.connected ? g_mouse.port : 0), opt_mouse);
            } else if (opt_sel == 1) {
                back_color = (u8)((back_color + NUM_BACKS + dir) % NUM_BACKS);
            } else if (opt_sel == 2) {
                theme = (u8)((theme + NUM_THEMES + dir) % NUM_THEMES);
                theme_dirty = 1;
            } else if (opt_sel == 3) {
                soundSetEnabled(!soundGetEnabled());
            } else if (opt_sel == 4) {
                soundMusicSetMode((u8)((soundMusicMode() + 7 + dir) % 7));
            } else {
                soundPlay(SFX_CLICK); uiEnterMain(); ui_sel = menu_cnt - 1; return;
            }
            soundPlay(SFX_CLICK);
            g_game.needsRedraw = 1;
        }
    }
}

// Monta o tilemap do BG2 com as cartas que estao sendo arrastadas (origem do mapa = canto da carta)
static void buildDragMap(void) {
    u8 k;
    u16 i;
    for (i = 0; i < 1024; i++) drag_map[i] = 0;
    for (k = 0; k < d_n; k++) {
        Card c;
        u8 idx;
        if (d_zone == ZONE_WASTE)           c = g_game.waste[g_game.wasteCount - 1];
        else if (d_zone == ZONE_FOUNDATION) c = g_game.foundation[d_col][g_game.foundationCount[d_col] - 1];
        else                                c = g_game.tableau[d_col][d_idx + k];
        idx = (u8)(c.suit * 13 + (c.value - 1));
        // paleta 1 (amarelada) + bit de prioridade (0x2000): fica por cima do BG1
        drawCardMapTo(drag_map, 0, k, &card_map[idx][0], (u16)(PAL_SELECTED << 10) | 0x2000);
    }
}

static void startDrag(void) {
    gameSelectCard(d_zone, d_col, d_idx);
    grab_x = press_x - d_ox;
    grab_y = press_y - d_oy;
    dragging = 1;
    drag_pending = 0;
    buildDragMap();
    bg2_map_dirty = 1;
    setBg2(BG2_DRAG);
    g_game.needsRedraw = 1;        // redesenha o tabuleiro sem as cartas pegas
}

static void cancelDrag(void) {
    if (dragging) {
        dragging = 0;
        setBg2(BG2_OFF);
    }
    drag_pending = 0;
}

// Cursor: sprite 0 (16x16) = mao do Mario Paint (tile 0 = aberta, tile 2 = fechada)
static void updateSprites(void) {
    s16 cx = g_mouse.x - 4;
    s16 cy = g_mouse.y - 1;
    u8 handTile;
    if (cx < 0) cx = 0;
    if (cy < 0) cy = 0;

    handTile = (g_mouse.left_held || g_game.sel.active) ? 2 : 0;
    oamSet(0, (u16)cx, (u16)cy, 3, 0, 0, handTile, 0);
    oamSetEx(0, OBJ_SMALL, OBJ_SHOW);
}

int main(void) {
    u8 i;

    consoleInit();
    soundInit();

    // BG1: tiles 4bpp + paleta 0
    bgInitTileSet(0, &tileset_til, &tileset_pal, 0,
                  (&tileset_til_end - &tileset_til),
                  (&tileset_pal_end - &tileset_pal),
                  BG_16COLORS, VRAM_BG_TILES);

    // Paleta 1 (CGRAM 16..31): logotipo (menu) ou cartas selecionadas (jogo)
    loadPal(16, pal_title, 16);
    applyThemePalette();
    // Paletas 2..7: versos das cartas em 6 cores
    for (i = 0; i < NUM_BACKS; i++) {
        loadPal((u8)((PAL_BACK0 + i) * 16), pal_back[i], 16);
    }

    // Sprites
    oamInitGfxSet(&sprites_til, (&sprites_til_end - &sprites_til),
                  &sprites_pal, (&sprites_pal_end - &sprites_pal),
                  0, VRAM_OBJ_TILES, OBJ_SIZE16_L32);

    bgSetMapPtr(0, VRAM_BG_MAP, SC_32x32);
    bgSetGfxPtr(1, VRAM_BG_TILES);
    bgSetMapPtr(1, VRAM_DRAG_MAP, SC_32x32);
    setMode(BG_MODE1, 0);
    bgSetEnable(0);
    bgSetDisable(1);
    bgSetDisable(2);

    pmInit();
    g_game.state = STATE_TITLE;
    ui_mode = UI_INTRO;
    for (i = 0; i < TITLE_N; i++) { let_st[i] = 0; let_y[i] = -72; let_v[i] = 0; }
    buildTitleMap();
    setBg2(BG2_TITLE);
    g_game.needsRedraw = 1;

    setBrightness(0);
    setScreenOn();

    while (1) {
        frame_counter++;
        pmUpdate();
        pad_dn = padsDown(0) | padsDown(1);
        if ((frame_counter & 3) == 0) rngSeed((u16)(frame_counter * 31 + g_mouse.x * 257 + g_mouse.y * 7 + pad_dn));

        if (ui_mode != UI_NONE) {
            uiUpdate();
        } else {
            // Botao direito do mouse alterna a velocidade
            if (g_mouse.right_pressed && g_mouse.connected) {
                pmCycleSensitivity();
                soundPlay(SFX_CLICK);
            }

            // Abre o menu: START ou botao MENU no topo
            if ((pad_dn & KEY_START) ||
                (g_mouse.left_pressed && g_mouse.y < 8 && g_mouse.x >= 134 && g_mouse.x <= 168)) {
                cancelDrag();
                soundPlay(SFX_CLICK);
                uiOpenFromGame();
            } else if (g_game.state == STATE_PLAY) {
                if (g_mouse.left_pressed) {
                    if (gamePickAt(g_mouse.x, g_mouse.y, &d_zone, &d_col, &d_idx, &d_ox, &d_oy, &d_n)) {
                        // Carta pegavel: espera para ver se vira clique ou arrasto
                        drag_pending = 1;
                        drag_dbl = g_mouse.double_clicked;
                        press_x = g_mouse.x;
                        press_y = g_mouse.y;
                    } else {
                        gameHandleClick(g_mouse.x, g_mouse.y, g_mouse.double_clicked);
                        g_game.needsRedraw = 1;
                    }
                }

                if (drag_pending && g_mouse.left_held) {
                    s16 mdx = g_mouse.x - press_x;
                    s16 mdy = g_mouse.y - press_y;
                    if (mdx < 0) mdx = -mdx;
                    if (mdy < 0) mdy = -mdy;
                    if (mdx >= 4 || mdy >= 4) startDrag();
                }

                if (g_mouse.left_released || (!g_mouse.left_held && (drag_pending || dragging))) {
                    if (dragging) {
                        // Solta no destino sob o centro da carta arrastada
                        gameDropAt(g_mouse.x - grab_x + 16, g_mouse.y - grab_y + 20);
                        dragging = 0;
                        setBg2(BG2_OFF);
                    } else if (drag_pending) {
                        // Nao arrastou: era um clique normal (selecionar / mover / clique duplo)
                        gameHandleClick(press_x, press_y, drag_dbl);
                        g_game.needsRedraw = 1;
                    }
                    drag_pending = 0;
                }
            } else if (g_game.state == STATE_WIN) {
                win_timer++;
                if (win_timer == WIN_FANFARE_FRAME) {
                    soundPlay(SFX_WIN);          // espera os efeitos anteriores terminarem de ser enviados ao SPC
                }
                if ((win_timer % 60) == 1) {
                    g_game.needsRedraw = 1;      // atualiza a contagem regressiva
                }
                if (g_mouse.left_pressed || win_timer >= WIN_AUTO_FRAMES) {
                    rngSeed((u16)(frame_counter ^ (g_mouse.x << 8) ^ g_mouse.y));
                    soundPlay(SFX_CARD);
                    gameInit(g_game.drawCount);
                }
            }

            if (g_game.state == STATE_WIN && prev_state != STATE_WIN) {
                win_timer = 0;
                g_game.needsRedraw = 1;
            }
            prev_state = g_game.state;

            if (g_game.state != STATE_PLAY) cancelDrag();
        }

        updateSprites();
        soundUpdate();

        // Renderiza o tilemap ANTES do VBlank (e lento demais para caber dentro dele)
        if (g_game.needsRedraw) {
            if (ui_mode != UI_NONE) renderUi();
            else                    renderBoard();
        }

        soundUpdate();   // renderizar demora: alimenta o stream de audio de novo antes do VBlank

        WaitForVBlank();

        // DMA no inicio do VBlank
        if (g_game.needsRedraw) {
            dmaCopyVram((u8*)bg_map, VRAM_BG_MAP, sizeof(bg_map));
            g_game.needsRedraw = 0;
        }

        // BG2: logotipo (menu) ou cartas arrastadas
        if (bg2_map_dirty) {
            dmaCopyVram((u8*)drag_map, VRAM_DRAG_MAP, 18 * 64);
            bg2_map_dirty = 0;
        }
        if (bg2_state_dirty) {
            if (bg2_mode == BG2_OFF) {
                bgSetDisable(1);
            } else {
                bgSetEnable(1);
                if (bg2_mode == BG2_TITLE) bgSetScroll(1, (u16)(-4) & 0xFF, 0);
            }
            bg2_state_dirty = 0;
        }
        if (bg2_mode == BG2_DRAG && dragging) {
            bgSetScroll(1, (u16)(-(g_mouse.x - grab_x)) & 0xFF, (u16)(-(g_mouse.y - grab_y)) & 0xFF);
        }

        // Paleta 1 (logotipo <-> cartas selecionadas) e brilho dourado do logotipo
        if (theme_dirty) { applyThemePalette(); theme_dirty = 0; }
        if (pal_req) {
            const u16 *src = (pal_req == 1) ? pal_title : pal_selected;
            loadPal(16, src, 16);
            pal_req = 0;
        } else if (bg2_mode == BG2_TITLE) {
            if (flash_t) {
                for (i = 0; i < 8; i++) tmp_pal[i] = 0x7FFF;
                loadPal(19, tmp_pal, 8);
                flash_t--;
                if (flash_t == 0) pal_req = 1;
            } else if ((frame_counter % 5) == 0) {
                shimmer++;
                for (i = 0; i < 8; i++) tmp_pal[i] = pal_title[3 + ((i + shimmer) & 7)];
                loadPal(19, tmp_pal, 8);
            }
        }

        // Fade-in inicial
        if (frame_counter < 30) setBrightness((u8)(frame_counter >> 1));
        else if (frame_counter == 30) setBrightness(15);
    }

    return 0;
}

#ifndef SOLITAIRE_H
#define SOLITAIRE_H

#include <snes.h>

// Suits: 0 = Clubs (C), 1 = Diamonds (D), 2 = Hearts (H), 3 = Spades (S)
// Values: 1 = Ace (A) .. 13 = King (K)
typedef struct {
    u8 suit;     // 0..3
    u8 value;    // 1..13
    u8 faceUp;   // 1 = face up, 0 = face down
} Card;

// Selection zones (mirrors Unity's slot1 + location metadata)
#define ZONE_NONE       0
#define ZONE_DECK       1
#define ZONE_WASTE      2
#define ZONE_FOUNDATION 3
#define ZONE_TABLEAU    4

typedef struct {
    u8 active;
    u8 zone;       // ZONE_WASTE, ZONE_FOUNDATION, or ZONE_TABLEAU
    u8 col;        // 0..3 for foundation, 0..6 for tableau
    u8 index;      // card index within tableau column
} Selection;

// Game modes (from Unity's README / Solitaire.cs qtdCards: 1 = Iniciante / Draw 1, 3 = Classico / Draw 3)
#define MODE_DRAW_1 1
#define MODE_DRAW_3 3

// Game state
#define STATE_TITLE 0
#define STATE_PLAY  1
#define STATE_WIN   2

typedef struct {
    u8 state;
    u8 drawCount;          // 1 or 3 cards drawn from Stock
    u16 moves;
    u16 score;

    Card stock[24];
    u8 stockCount;

    Card waste[24];
    u8 wasteCount;

    Card foundation[4][13];
    u8 foundationCount[4];

    Card tableau[7][20];
    u8 tableauCount[7];

    Selection sel;
    u8 needsRedraw;
} SolitaireGame;

extern SolitaireGame g_game;

void rngSeed(u16 seed);
void gameInit(u8 drawCount);
void gameHandleClick(s16 mx, s16 my, u8 isDoubleClick);
void gameClearSelection(void);
void gameAutoMove(void);
u8 gameCheckWin(void);

// Arrastar e soltar
u8 gamePickAt(s16 mx, s16 my, u8 *zone, u8 *col, u8 *index, s16 *ox, s16 *oy, u8 *n);
void gameSelectCard(u8 zone, u8 col, u8 index);
u8 gameDropAt(s16 cx, s16 cy);

#endif

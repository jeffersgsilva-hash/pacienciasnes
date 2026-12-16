#include "solitaire.h"
#include "sound.h"

SolitaireGame g_game;

// Multi-step 16-bit LFSR PRNG (avoids low-bit correlation)
static u16 rng_state = 0xACE1u;

static u16 rngNext(void) {
    u8 step;
    for (step = 0; step < 8; step++) {
        u16 bit = ((rng_state >> 0) ^ (rng_state >> 2) ^ (rng_state >> 3) ^ (rng_state >> 5)) & 1u;
        rng_state = (u16)((rng_state >> 1) | (bit << 15));
    }
    return (u16)(rng_state ^ (rng_state >> 8) ^ (rng_state << 5));
}

void rngSeed(u16 seed) {
    u8 i;
    if (seed != 0) rng_state ^= (u16)(seed * 257u + 0x5555u);
    if (rng_state == 0) rng_state = 0xACE1u;
    for (i = 0; i < 8; i++) rngNext();
}

static u8 isRedSuit(u8 suit) {
    // 1 = Diamonds, 2 = Hearts are red; 0 = Clubs, 3 = Spades are black
    return (suit == 1 || suit == 2) ? 1 : 0;
}

void gameClearSelection(void) {
    g_game.sel.active = 0;
    g_game.sel.zone = ZONE_NONE;
    g_game.sel.col = 0;
    g_game.sel.index = 0;
}

static u16 win_auto_timer = 0;

static u8 allCardsUncoveredAndStockEmpty(void) {
    u8 c, idx;
    if (g_game.stockCount > 0 || g_game.wasteCount > 0) return 0;
    for (c = 0; c < 7; c++) {
        for (idx = 0; idx < g_game.tableauCount[c]; idx++) {
            if (!g_game.tableau[c][idx].faceUp) return 0;
        }
    }
    return 1;
}

static void autoCascadeToFoundation(void) {
    u8 cascadeAll;
    u8 movedAny = 1;

    while (movedAny) {
        u8 c, f;
        movedAny = 0;
        cascadeAll = allCardsUncoveredAndStockEmpty();

        // Check top card of each tableau column
        for (c = 0; c < 7; c++) {
            u8 cnt = g_game.tableauCount[c];
            if (cnt > 0 && g_game.tableau[c][cnt - 1].faceUp) {
                Card topC = g_game.tableau[c][cnt - 1];
                if (cascadeAll || topC.value <= 2) {
                    for (f = 0; f < 4; f++) {
                        u8 fCnt = g_game.foundationCount[f];
                        u8 canGo = 0;
                        if (fCnt == 0 && topC.value == 1) canGo = 1;
                        else if (fCnt > 0) {
                            Card topF = g_game.foundation[f][fCnt - 1];
                            if (topF.suit == topC.suit && topC.value == topF.value + 1) canGo = 1;
                        }
                        if (canGo) {
                            g_game.foundation[f][fCnt].suit = topC.suit;
                            g_game.foundation[f][fCnt].value = topC.value;
                            g_game.foundation[f][fCnt].faceUp = 1;
                            g_game.foundationCount[f]++;
                            g_game.tableauCount[c]--;
                            g_game.score += 10;
                            if (g_game.tableauCount[c] > 0 && !g_game.tableau[c][g_game.tableauCount[c] - 1].faceUp) {
                                g_game.tableau[c][g_game.tableauCount[c] - 1].faceUp = 1;
                                g_game.score += 5;
                            }
                            movedAny = 1;
                            break;
                        }
                    }
                }
            }
            if (movedAny) break;
        }

        // Check top card of waste pile
        if (!movedAny && g_game.wasteCount > 0) {
            Card topW = g_game.waste[g_game.wasteCount - 1];
            if (topW.value <= 2) {
                for (f = 0; f < 4; f++) {
                    u8 fCnt = g_game.foundationCount[f];
                    u8 canGo = 0;
                    if (fCnt == 0 && topW.value == 1) canGo = 1;
                    else if (fCnt > 0) {
                        Card topF = g_game.foundation[f][fCnt - 1];
                        if (topF.suit == topW.suit && topW.value == topF.value + 1) canGo = 1;
                    }
                    if (canGo) {
                        g_game.foundation[f][fCnt].suit = topW.suit;
                        g_game.foundation[f][fCnt].value = topW.value;
                        g_game.foundation[f][fCnt].faceUp = 1;
                        g_game.foundationCount[f]++;
                        g_game.wasteCount--;
                        g_game.score += 10;
                        movedAny = 1;
                        break;
                    }
                }
            }
        }
    }
}

static void swapDeckBytes(u8 *deck, u8 a, u8 b) {
    u8 tmp = deck[a];
    deck[a] = deck[b];
    deck[b] = tmp;
}

void gameInit(u8 drawCount) {
    // Use 1-byte card IDs (0..51) during shuffle so 816-tcc never corrupts struct copies!
    // id = suit * 13 + (value - 1)  -->  suit = id / 13, value = (id % 13) + 1
    u8 deck[52];
    u8 i, j, idx;
    static const u8 goodSlots[12] = {0, 7, 13, 18, 22, 25, 27, 51, 50, 49, 48, 47};
    u8 gPos = 0;

    g_game.drawCount = (drawCount == MODE_DRAW_3) ? MODE_DRAW_3 : MODE_DRAW_1;
    win_auto_timer = 0;
    g_game.moves = 0;
    g_game.score = 0;
    g_game.stockCount = 0;
    g_game.wasteCount = 0;
    gameClearSelection();

    for (i = 0; i < 4; i++) {
        g_game.foundationCount[i] = 0;
    }
    for (i = 0; i < 7; i++) {
        g_game.tableauCount[i] = 0;
    }

    // 1. Initialize exact 52 unique cards (0..51)
    for (i = 0; i < 52; i++) {
        deck[i] = i;
    }

    // 2. Clean 1-byte Fisher-Yates shuffle (2 passes, strictly in-place swaps)
    for (j = 0; j < 2; j++) {
        for (i = 51; i > 0; i--) {
            u8 k = (u8)(rngNext() % (u16)(i + 1));
            swapDeckBytes(deck, i, k);
        }
    }

    // 3. Easy-mode accessibility via pure in-place swaps (100% preserves 52 unique cards!)
    for (i = 0; i < 52 && gPos < 10; i++) {
        u8 val = (u8)(deck[i] % 13);
        if (val == 0 || val == 1) {
            u8 target = goodSlots[gPos];
            u8 tVal = (u8)(deck[target] % 13);
            if (tVal != 0 && tVal != 1) {
                swapDeckBytes(deck, i, target);
            }
            gPos++;
        }
    }

    // 4. Deal to 7 tableau columns (1..7 cards, top card faceUp)
    idx = 0;
    for (i = 0; i < 7; i++) {
        for (j = i; j < 7; j++) {
            u8 id = deck[idx++];
            u8 cnt = g_game.tableauCount[j];
            g_game.tableau[j][cnt].suit = (u8)(id / 13);
            g_game.tableau[j][cnt].value = (u8)((id % 13) + 1);
            g_game.tableau[j][cnt].faceUp = (j == i) ? 1 : 0;
            g_game.tableauCount[j] = (u8)(cnt + 1);
        }
    }

    // 5. Remaining 24 cards go to Stock pile
    while (idx < 52) {
        u8 id = deck[idx++];
        u8 sc = g_game.stockCount;
        g_game.stock[sc].suit = (u8)(id / 13);
        g_game.stock[sc].value = (u8)((id % 13) + 1);
        g_game.stock[sc].faceUp = 0;
        g_game.stockCount = (u8)(sc + 1);
    }

    autoCascadeToFoundation();

    g_game.state = STATE_PLAY;
    g_game.needsRedraw = 1;
}

// Deal from Stock to Waste or Restack Waste back into Stock (mirrors DealFromDeck & RestackTopDeck)
static void dealFromStock(void) {
    u8 count, i;
    gameClearSelection();

    if (g_game.stockCount > 0) {
        count = g_game.drawCount;
        if (count > g_game.stockCount) count = g_game.stockCount;
        for (i = 0; i < count; i++) {
            u8 sIdx = --g_game.stockCount;
            u8 wIdx = g_game.wasteCount++;
            g_game.waste[wIdx].suit = g_game.stock[sIdx].suit;
            g_game.waste[wIdx].value = g_game.stock[sIdx].value;
            g_game.waste[wIdx].faceUp = 1;
        }
        autoCascadeToFoundation();
        g_game.moves++;
        if (gameCheckWin()) {
            g_game.state = STATE_WIN;
            soundPlay(SFX_WIN);
        } else {
            soundPlay(SFX_CARD);
        }
    } else if (g_game.wasteCount > 0) {
        // Restack waste back into stock in original order
        while (g_game.wasteCount > 0) {
            u8 wIdx = --g_game.wasteCount;
            u8 sIdx = g_game.stockCount++;
            g_game.stock[sIdx].suit = g_game.waste[wIdx].suit;
            g_game.stock[sIdx].value = g_game.waste[wIdx].value;
            g_game.stock[sIdx].faceUp = 0;
        }
        if (g_game.score >= 20) g_game.score -= 20;
        else g_game.score = 0;
        g_game.moves++;
        soundPlay(SFX_CARD);
    } else {
        soundPlay(SFX_ERROR);
    }
    g_game.needsRedraw = 1;
}

// Get currently selected top card
static u8 getSelectedCard(Card *outCard) {
    if (!g_game.sel.active) return 0;
    if (g_game.sel.zone == ZONE_WASTE && g_game.wasteCount > 0) {
        *outCard = g_game.waste[g_game.wasteCount - 1];
        return 1;
    }
    if (g_game.sel.zone == ZONE_FOUNDATION) {
        u8 f = g_game.sel.col;
        if (g_game.foundationCount[f] > 0) {
            *outCard = g_game.foundation[f][g_game.foundationCount[f] - 1];
            return 1;
        }
    }
    if (g_game.sel.zone == ZONE_TABLEAU) {
        u8 c = g_game.sel.col;
        u8 idx = g_game.sel.index;
        if (idx < g_game.tableauCount[c]) {
            *outCard = g_game.tableau[c][idx];
            return 1;
        }
    }
    return 0;
}

// Try moving selected card(s) to target Foundation slot f (0..3)
static u8 tryMoveToFoundation(u8 f) {
    Card src;
    u8 fCount;
    if (!getSelectedCard(&src)) return 0;

    // Only single top cards can move to Foundation (mirrors HasNoChildren in UserInput.cs)
    if (g_game.sel.zone == ZONE_TABLEAU) {
        if (g_game.sel.index != g_game.tableauCount[g_game.sel.col] - 1) return 0;
    }

    fCount = g_game.foundationCount[f];
    if (fCount == 0) {
        if (src.value != 1) return 0; // Must be Ace
    } else {
        Card topF = g_game.foundation[f][fCount - 1];
        if (topF.suit != src.suit || src.value != topF.value + 1) return 0;
    }

    // Execute move
    g_game.foundation[f][fCount] = src;
    g_game.foundationCount[f]++;

    if (g_game.sel.zone == ZONE_WASTE) {
        g_game.wasteCount--;
        g_game.score += 10;
    } else if (g_game.sel.zone == ZONE_FOUNDATION) {
        g_game.foundationCount[g_game.sel.col]--;
    } else if (g_game.sel.zone == ZONE_TABLEAU) {
        u8 sc = g_game.sel.col;
        g_game.tableauCount[sc]--;
        g_game.score += 10;
        // Auto-flip newly exposed card in tableau
        if (g_game.tableauCount[sc] > 0 && !g_game.tableau[sc][g_game.tableauCount[sc] - 1].faceUp) {
            g_game.tableau[sc][g_game.tableauCount[sc] - 1].faceUp = 1;
            g_game.score += 5;
        }
    }

    g_game.moves++;
    gameClearSelection();
    g_game.needsRedraw = 1;

    if (gameCheckWin()) {
        g_game.state = STATE_WIN;
        soundPlay(SFX_WIN);
    } else {
        soundPlay(SFX_STACK);
    }
    return 1;
}

// Try moving selected card (or sub-stack) to target Tableau column dstCol (0..6)
static u8 tryMoveToTableau(u8 dstCol) {
    Card src;
    u8 dstCount;
    if (!getSelectedCard(&src)) return 0;
    if (g_game.sel.zone == ZONE_TABLEAU && g_game.sel.col == dstCol) return 0;

    dstCount = g_game.tableauCount[dstCol];
    if (dstCount == 0) {
        // Easy mode: allow any card or valid sub-stack to occupy an empty tableau column
    } else {
        Card dstTop = g_game.tableau[dstCol][dstCount - 1];
        if (!dstTop.faceUp) return 0;
        // Alternating colors & descending value (mirrors Stackable() in UserInput.cs)
        if (isRedSuit(src.suit) == isRedSuit(dstTop.suit)) return 0;
        if (src.value + 1 != dstTop.value) return 0;
    }

    // Execute move (supports moving entire face-up sub-stacks between tableau columns!)
    if (g_game.sel.zone == ZONE_WASTE) {
        if (g_game.tableauCount[dstCol] >= 19) return 0;
        g_game.tableau[dstCol][g_game.tableauCount[dstCol]++] = src;
        g_game.wasteCount--;
        g_game.score += 5;
    } else if (g_game.sel.zone == ZONE_FOUNDATION) {
        if (g_game.tableauCount[dstCol] >= 19) return 0;
        g_game.tableau[dstCol][g_game.tableauCount[dstCol]++] = src;
        g_game.foundationCount[g_game.sel.col]--;
        if (g_game.score >= 15) g_game.score -= 15;
    } else if (g_game.sel.zone == ZONE_TABLEAU) {
        u8 sc = g_game.sel.col;
        u8 startIdx = g_game.sel.index;
        u8 countToMove = g_game.tableauCount[sc] - startIdx;
        u8 k;
        if (g_game.tableauCount[dstCol] + countToMove > 19) return 0;

        for (k = 0; k < countToMove; k++) {
            u8 dIdx = g_game.tableauCount[dstCol]++;
            g_game.tableau[dstCol][dIdx].suit = g_game.tableau[sc][startIdx + k].suit;
            g_game.tableau[dstCol][dIdx].value = g_game.tableau[sc][startIdx + k].value;
            g_game.tableau[dstCol][dIdx].faceUp = g_game.tableau[sc][startIdx + k].faceUp;
        }
        g_game.tableauCount[sc] = startIdx;

        // Flip newly uncovered card if face down
        if (g_game.tableauCount[sc] > 0 && !g_game.tableau[sc][g_game.tableauCount[sc] - 1].faceUp) {
            g_game.tableau[sc][g_game.tableauCount[sc] - 1].faceUp = 1;
            g_game.score += 5;
        }
    }

    autoCascadeToFoundation();
    g_game.moves++;
    gameClearSelection();
    g_game.needsRedraw = 1;
    if (gameCheckWin()) {
        g_game.state = STATE_WIN;
        soundPlay(SFX_WIN);
    } else {
        soundPlay(SFX_CARD);
    }
    return 1;
}

// Auto-stack top exposed card to matching Foundation (mirrors AutoStack() in UserInput.cs)
void gameAutoMove(void) {
    Card src;
    u8 f;
    if (!getSelectedCard(&src)) return;
    for (f = 0; f < 4; f++) {
        if (tryMoveToFoundation(f)) return;
    }
    soundPlay(SFX_ERROR);
}

// Check if all 4 foundations have 13 cards (total 52) and auto-restart after victory fanfare
u8 gameCheckWin(void) {
    u8 total = g_game.foundationCount[0] + g_game.foundationCount[1] +
               g_game.foundationCount[2] + g_game.foundationCount[3];
    if (total >= 52) {
        if (g_game.state != STATE_WIN) {
            g_game.state = STATE_WIN;
            g_game.needsRedraw = 1;
            win_auto_timer = 1;
            soundPlay(SFX_WIN);
        } else {
            win_auto_timer++;
            // Auto-restart new deal after ~3 seconds (180 frames at 60Hz)
            if (win_auto_timer >= 180) {
                rngSeed((u16)(g_game.moves * 37u + win_auto_timer));
                gameInit(g_game.drawCount);
                return 0;
            }
        }
        return 1;
    }
    return 0;
}

// Hit-test do cursor (mx, my) em pixels. Cartas = 4x5 tiles (32x40 px), colunas a cada 32 px:
//   Barra superior (HUD):  Y = 0..7
//   Linha de cima:         Y = 8..47
//     Monte:      X = 16..47      (coluna 0)
//     Descarte:   X = 48..111     (colunas 1..2, em leque no modo 3 cartas)
//     Fundacao f: X = 112+32f .. 143+32f   (colunas 3..6)
//   Tableau col c: X = 16+32c .. 47+32c, Y >= 56, cada carta desce 8 px (a ultima mostra 40 px)
void gameHandleClick(s16 mx, s16 my, u8 isDoubleClick) {
    u8 col;

    // Clicking anywhere after winning immediately starts a new game
    if (g_game.state == STATE_WIN) {
        rngSeed((u16)(mx * 31 + my * 17 + g_game.moves));
        soundPlay(SFX_CARD);
        gameInit(g_game.drawCount);
        return;
    }

    // Botoes da barra superior: "NOVO" (X 176..207) e "M:1/3" (X 216..239)
    if (my < 8) {
        if (mx >= 172 && mx <= 214) {
            rngSeed((u16)(mx * 31 + my * 17 + g_game.moves));
            soundPlay(SFX_CARD);
            gameInit(g_game.drawCount);
            return;
        }
        if (mx >= 216 && mx <= 254) {
            u8 nextMode = (g_game.drawCount == MODE_DRAW_1) ? MODE_DRAW_3 : MODE_DRAW_1;
            soundPlay(SFX_CLICK);
            gameInit(nextMode);
            return;
        }
    }

    // Linha de cima (Y = 8..51)
    if (my >= 8 && my <= 51) {
        // 1. Monte
        if (mx >= 14 && mx <= 47) {
            dealFromStock();
            return;
        }

        // 2. Descarte
        if (mx >= 48 && mx <= 111) {
            if (g_game.wasteCount > 0) {
                if (g_game.sel.active && g_game.sel.zone == ZONE_WASTE) {
                    if (isDoubleClick) {
                        gameAutoMove();
                    } else {
                        gameClearSelection();
                    }
                } else {
                    g_game.sel.active = 1;
                    g_game.sel.zone = ZONE_WASTE;
                    g_game.sel.col = 0;
                    g_game.sel.index = g_game.wasteCount - 1;
                    soundPlay(SFX_CLICK);
                }
                g_game.needsRedraw = 1;
            }
            return;
        }

        // 3. Fundacoes 0..3
        for (col = 0; col < 4; col++) {
            s16 fx0 = 112 + (s16)col * 32;
            s16 fx1 = fx0 + 31;
            if (mx >= fx0 && mx <= fx1) {
                if (g_game.sel.active) {
                    if (g_game.sel.zone == ZONE_FOUNDATION && g_game.sel.col == col) {
                        gameClearSelection();
                    } else if (!tryMoveToFoundation(col)) {
                        if (g_game.foundationCount[col] > 0) {
                            g_game.sel.active = 1;
                            g_game.sel.zone = ZONE_FOUNDATION;
                            g_game.sel.col = col;
                            g_game.sel.index = g_game.foundationCount[col] - 1;
                        } else {
                            gameClearSelection();
                        }
                    }
                } else if (g_game.foundationCount[col] > 0) {
                    g_game.sel.active = 1;
                    g_game.sel.zone = ZONE_FOUNDATION;
                    g_game.sel.col = col;
                    g_game.sel.index = g_game.foundationCount[col] - 1;
                    soundPlay(SFX_CLICK);
                }
                g_game.needsRedraw = 1;
                return;
            }
        }
    }

    // Tableau (Y >= 56)
    if (my >= 56) {
        for (col = 0; col < 7; col++) {
            s16 tx0 = 16 + (s16)col * 32;
            s16 tx1 = tx0 + 31;
            if (mx >= tx0 && mx <= tx1) {
                u8 cnt = g_game.tableauCount[col];

                // Empty tableau column
                if (cnt == 0) {
                    if (g_game.sel.active) {
                        if (!tryMoveToTableau(col)) {
                            soundPlay(SFX_ERROR);
                            gameClearSelection();
                        }
                    }
                    return;
                }

                // Determine which card index in the column was clicked (each card steps 8px vertically; last card is 32px tall)
                s16 relY = my - 56;
                s16 maxY = (s16)(cnt - 1) * 8 + 40;
                if (relY < 0 || relY > maxY) {
                    gameClearSelection();
                    return;
                }

                u8 clickedIdx = (u8)(relY / 8);
                if (clickedIdx >= cnt) clickedIdx = cnt - 1;

                Card clickedCard = g_game.tableau[col][clickedIdx];

                // If face-down card clicked: only flip if it's the bottom-most exposed card (mirrors Blocked() in UserInput.cs)
                if (!clickedCard.faceUp) {
                    if (clickedIdx == cnt - 1) {
                        g_game.tableau[col][clickedIdx].faceUp = 1;
                        g_game.score += 5;
                        autoCascadeToFoundation();
                        g_game.moves++;
                        gameClearSelection();
                        g_game.needsRedraw = 1;
                        if (gameCheckWin()) {
                            g_game.state = STATE_WIN;
                            soundPlay(SFX_WIN);
                        } else {
                            soundPlay(SFX_CARD);
                        }
                    } else {
                        soundPlay(SFX_ERROR);
                    }
                    return;
                }

                // Face-up card clicked:
                if (g_game.sel.active) {
                    // Clicking the already-selected card -> double-click auto-moves to foundation, single click deselects
                    if (g_game.sel.zone == ZONE_TABLEAU && g_game.sel.col == col && g_game.sel.index == clickedIdx) {
                        if (isDoubleClick && clickedIdx == cnt - 1) {
                            gameAutoMove();
                        } else {
                            gameClearSelection();
                        }
                        return;
                    }

                    // Try stacking onto this column
                    if (tryMoveToTableau(col)) {
                        return;
                    }
                }

                // Otherwise select this face-up card (and any cards stacked below it!)
                g_game.sel.active = 1;
                g_game.sel.zone = ZONE_TABLEAU;
                g_game.sel.col = col;
                g_game.sel.index = clickedIdx;
                soundPlay(SFX_CLICK);
                return;
            }
        }
    }

    // Clicking empty green felt clears selection
    gameClearSelection();
}

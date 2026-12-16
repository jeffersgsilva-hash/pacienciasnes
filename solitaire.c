#include "solitaire.h"
#include "sound.h"

SolitaireGame g_game;

// Hardware-assisted LFSR PRNG seeded by frame counter + mouse jitter
static u16 rng_state = 0xACE1u;

static u16 rngNext(void) {
    u16 bit = ((rng_state >> 0) ^ (rng_state >> 2) ^ (rng_state >> 3) ^ (rng_state >> 5)) & 1u;
    rng_state = (rng_state >> 1) | (bit << 15);
    return rng_state;
}

void rngSeed(u16 seed) {
    if (seed != 0) rng_state ^= seed;
    if (rng_state == 0) rng_state = 0xACE1u;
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

void gameInit(u8 drawCount) {
    Card deck[52];
    u8 i, j, idx = 0;

    g_game.drawCount = (drawCount == MODE_DRAW_3) ? MODE_DRAW_3 : MODE_DRAW_1;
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

    // Generate 52 cards (mirrors Solitaire.GenerateDeck)
    for (i = 0; i < 4; i++) {
        for (j = 1; j <= 13; j++) {
            deck[idx].suit = i;
            deck[idx].value = j;
            deck[idx].faceUp = 0;
            idx++;
        }
    }

    // Fisher-Yates Shuffle (mirrors Solitaire.Shuffle)
    for (i = 51; i > 0; i--) {
        u8 k = (u8)(rngNext() % (i + 1));
        Card tmp = deck[k];
        deck[k] = deck[i];
        deck[i] = tmp;
    }

    // Deal to 7 tableau columns (1..7 cards, top card faceUp — mirrors SolitaireSort & SolitaireDeal)
    idx = 0;
    for (i = 0; i < 7; i++) {
        for (j = i; j < 7; j++) {
            Card c = deck[idx++];
            c.faceUp = (j == i) ? 1 : 0;
            g_game.tableau[j][g_game.tableauCount[j]++] = c;
        }
    }

    // Remaining 24 cards go to Stock pile
    while (idx < 52) {
        Card c = deck[idx++];
        c.faceUp = 0;
        g_game.stock[g_game.stockCount++] = c;
    }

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
            Card c = g_game.stock[--g_game.stockCount];
            c.faceUp = 1;
            g_game.waste[g_game.wasteCount++] = c;
        }
        g_game.moves++;
        soundPlay(SFX_CARD);
    } else if (g_game.wasteCount > 0) {
        // Restack waste back into stock in original order
        while (g_game.wasteCount > 0) {
            Card c = g_game.waste[--g_game.wasteCount];
            c.faceUp = 0;
            g_game.stock[g_game.stockCount++] = c;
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
        // Only King (value == 13) can be placed on an empty tableau column (mirrors Bottom() in UserInput.cs)
        if (src.value != 13) return 0;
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
            g_game.tableau[dstCol][g_game.tableauCount[dstCol]++] = g_game.tableau[sc][startIdx + k];
        }
        g_game.tableauCount[sc] = startIdx;

        // Flip newly uncovered card if face down
        if (g_game.tableauCount[sc] > 0 && !g_game.tableau[sc][g_game.tableauCount[sc] - 1].faceUp) {
            g_game.tableau[sc][g_game.tableauCount[sc] - 1].faceUp = 1;
            g_game.score += 5;
        }
    }

    g_game.moves++;
    gameClearSelection();
    g_game.needsRedraw = 1;
    soundPlay(SFX_CARD);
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

// Check if all 4 foundations have 13 cards (total 52 — mirrors ScoreKeeper.HasWon())
u8 gameCheckWin(void) {
    u8 total = g_game.foundationCount[0] + g_game.foundationCount[1] +
               g_game.foundationCount[2] + g_game.foundationCount[3];
    return (total >= 52) ? 1 : 0;
}

// Hit-test cursor coordinates (mx, my) against board layout:
// Top bar HUD: Y = 0..7
// Top row cards: Y = 16..47 (tiles Y=2..5)
//   Stock: X = 16..39 (tile X=2..4)
//   Waste: X = 48..95 (tile X=6..11, fanned if Draw 3)
//   Foundations 0..3: X = 112..135, 144..167, 176..199, 208..231 (tiles X=14, 18, 22, 26)
// Tableau columns 0..6: X = 16+col*32 .. 39+col*32, Y = 56..215 (tile Y=7..26, 8px vertical step per card)
void gameHandleClick(s16 mx, s16 my, u8 isDoubleClick) {
    u8 col;

    // HUD Quick Buttons on Row 0 (Y = 0..10):
    // X = 176..215: "NEW" (New Deal)
    // X = 220..250: "M:1/3" (Toggle Draw-1 / Draw-3)
    if (my < 12) {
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

    // Top Row (Y = 14..50)
    if (my >= 14 && my <= 50) {
        // 1. Stock Pile (X = 14..42)
        if (mx >= 14 && mx <= 42) {
            dealFromStock();
            return;
        }

        // 2. Waste Pile (X = 46..102)
        if (mx >= 46 && mx <= 102) {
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
            }
            return;
        }

        // 3. Foundation Piles 0..3 (X = 112 + f*32 .. 136 + f*32)
        for (col = 0; col < 4; col++) {
            s16 fx0 = 110 + (s16)col * 32;
            s16 fx1 = fx0 + 28;
            if (mx >= fx0 && mx <= fx1) {
                if (g_game.sel.active) {
                    if (g_game.sel.zone == ZONE_FOUNDATION && g_game.sel.col == col) {
                        gameClearSelection();
                    } else if (!tryMoveToFoundation(col)) {
                        // Select top foundation card if non-empty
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
                return;
            }
        }
    }

    // Tableau Area (Y >= 54)
    if (my >= 54) {
        for (col = 0; col < 7; col++) {
            s16 tx0 = 14 + (s16)col * 32;
            s16 tx1 = tx0 + 28;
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
                s16 maxY = (s16)(cnt - 1) * 8 + 32;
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
                        g_game.moves++;
                        gameClearSelection();
                        g_game.needsRedraw = 1;
                        soundPlay(SFX_CARD);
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

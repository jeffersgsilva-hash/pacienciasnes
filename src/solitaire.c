#include "solitaire.h"
#include "sound.h"

SolitaireGame g_game;

// PRNG so com operacoes de 16 bits (as de 32 bits do compilador 816-tcc nao foram verificadas):
// um xorshift16 (periodo 65535) combinado com um congruencial linear de 16 bits, trocando
// as metades deste ultimo. Evita o defeito do LFSR antigo (cada saida era a anterior
// deslocada 1 bit, entao os numeros seguidos do embaralhamento eram muito correlacionados).
static u16 rng_a = 0xACE1u;
static u16 rng_b = 0x1D2Bu;

static u16 rngNext(void) {
    u16 x = rng_a;
    x ^= (u16)(x << 7);
    x ^= (u16)(x >> 9);
    x ^= (u16)(x << 8);
    rng_a = x;
    rng_b = (u16)(rng_b * 25173u + 13849u);
    return (u16)(x ^ (u16)((rng_b << 8) | (rng_b >> 8)));
}

// Mistura entropia (tempo, posicao do mouse...). Pode ser chamada todo quadro.
void rngSeed(u16 seed) {
    u8 i;
    rng_a ^= seed;
    rng_b += (u16)(seed * 3u + 0x6D2Bu);
    if (rng_a == 0) rng_a = 0xACE1u;
    for (i = 0; i < 8; i++) rngNext();      // descarta as primeiras saidas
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
    soundMusicNewGame();      // no modo musica aleatoria, troca de faixa a cada partida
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
        u8 k = (u8)(rngNext() % (u16)(i + 1));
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
        g_game.state = STATE_WIN;   // a fanfarra e tocada pelo laco principal (main.c)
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
        // Coluna vazia: no modo Classico (3 cartas) so Rei (value == 13), como no original (Bottom() em UserInput.cs).
        // No modo Iniciante (1 carta) qualquer carta ou sequencia pode ir para o espaco vazio.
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

// Hit-test do cursor (mx, my) em pixels. Cartas = 4x5 tiles (32x40 px), colunas a cada 32 px:
//   Barra superior (HUD):  Y = 0..7
//   Linha de cima:         Y = 8..47
//     Monte:      X = 16..47      (coluna 0)
//     Descarte:   X = 48..111     (colunas 1..2, em leque no modo 3 cartas)
//     Fundacao f: X = 112+32f .. 143+32f   (colunas 3..6)
//   Tableau col c: X = 16+32c .. 47+32c, Y >= 56, cada carta desce 8 px (a ultima mostra 40 px)
void gameHandleClick(s16 mx, s16 my, u8 isDoubleClick) {
    u8 col;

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

// ---------------------------------------------------------------------------
// Arrastar e soltar
// ---------------------------------------------------------------------------

// Diz se ha uma carta que pode ser pegada em (mx, my), sem alterar o estado do jogo.
// Devolve a zona/coluna/indice da carta, o canto superior esquerdo (ox, oy) em pixels
// e quantas cartas vao juntas (n): uma sequencia inteira no tableau, 1 nos demais casos.
u8 gamePickAt(s16 mx, s16 my, u8 *zone, u8 *col, u8 *index, s16 *ox, s16 *oy, u8 *n) {
    u8 c, f;

    if (my >= 8 && my <= 47) {
        if (mx >= 48 && mx <= 111) {
            u8 cnt = g_game.wasteCount;
            u8 show;
            s16 x0;
            if (cnt == 0) return 0;
            show = (g_game.drawCount == MODE_DRAW_3) ? 3 : 1;
            if (show > cnt) show = cnt;
            x0 = 48 + (s16)(show - 1) * 16;
            if (mx < x0 || mx > x0 + 31) return 0;
            *zone = ZONE_WASTE; *col = 0; *index = cnt - 1;
            *ox = x0; *oy = 8; *n = 1;
            return 1;
        }
        for (f = 0; f < 4; f++) {
            s16 fx0 = 112 + (s16)f * 32;
            if (mx >= fx0 && mx <= fx0 + 31) {
                if (g_game.foundationCount[f] == 0) return 0;
                *zone = ZONE_FOUNDATION; *col = f; *index = g_game.foundationCount[f] - 1;
                *ox = fx0; *oy = 8; *n = 1;
                return 1;
            }
        }
        return 0;
    }

    if (my >= 56) {
        for (c = 0; c < 7; c++) {
            s16 tx0 = 16 + (s16)c * 32;
            if (mx >= tx0 && mx <= tx0 + 31) {
                u8 cnt = g_game.tableauCount[c];
                s16 relY = my - 56;
                u8 idx;
                if (cnt == 0) return 0;
                if (relY < 0 || relY > (s16)(cnt - 1) * 8 + 40) return 0;
                idx = (u8)(relY / 8);
                if (idx >= cnt) idx = cnt - 1;
                if (!g_game.tableau[c][idx].faceUp) return 0;
                *zone = ZONE_TABLEAU; *col = c; *index = idx;
                *ox = tx0; *oy = 56 + (s16)idx * 8; *n = cnt - idx;
                return 1;
            }
        }
    }
    return 0;
}

void gameSelectCard(u8 zone, u8 col, u8 index) {
    g_game.sel.active = 1;
    g_game.sel.zone = zone;
    g_game.sel.col = col;
    g_game.sel.index = index;
}

// Solta a selecao atual no destino sob o CENTRO da carta arrastada (cx, cy).
// Sempre limpa a selecao. Devolve 1 se a jogada foi feita.
u8 gameDropAt(s16 cx, s16 cy) {
    u8 moved = 0, target = 0, c;

    if (cy < 52) {
        if (cx >= 112 && cx < 240) {
            c = (u8)((cx - 112) / 32);
            target = 1;
            if (g_game.sel.zone == ZONE_FOUNDATION && g_game.sel.col == c) target = 0;
            moved = tryMoveToFoundation(c);
        }
    } else if (cx >= 16 && cx < 240) {
        c = (u8)((cx - 16) / 32);
        target = 1;
        if (g_game.sel.zone == ZONE_TABLEAU && g_game.sel.col == c) target = 0;
        moved = tryMoveToTableau(c);
    }

    if (!moved) {
        if (target) soundPlay(SFX_ERROR);
        gameClearSelection();
    }
    g_game.needsRedraw = 1;
    return moved;
}

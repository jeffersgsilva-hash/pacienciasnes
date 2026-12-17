#!/usr/bin/env python3
"""Gera gfx/tileset.png (fonte + cartas 4x5 tiles) e src/cardgfx.c/.h.

Uso (na raiz do projeto):  python3 tools/gen_gfx.py
Requer Pillow. A fonte (tiles 64..127 do tileset antigo) e a textura da mesa
sao lidas de tools/font_base.png (copia do tileset original).
"""
import os, sys, math
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BASE = os.path.join(ROOT, 'tools', 'font_base.png')

# ---- paleta (indices 0..9 iguais ao tileset original) ----------------------
PAL = [(11,93,42),(15,110,51),(255,255,255),(190,190,190),(20,20,20),(216,30,30),
       (28,79,163),(74,134,232),(245,197,24),(30,138,68),(250,236,170),(150,110,0),
       (0,0,0),(0,0,0),(0,0,0),(0,0,0)]
G,TX,WH,LG,BK,RD,BL,LB,GD,SL,CR,DG = range(12)
SEL_WHITE = (255,232,120)          # branco das cartas selecionadas (paleta 1)

W,H = 32,40                        # carta = 4x5 tiles; arte em x=1..31

# ---- glifos 5x7 -------------------------------------------------------------
GL = {
'A':['.###.','#...#','#...#','#####','#...#','#...#','#...#'],
'2':['.###.','#...#','....#','...#.','..#..','.#...','#####'],
'3':['####.','....#','....#','.###.','....#','....#','####.'],
'4':['...#.','..##.','.#.#.','#..#.','#####','...#.','...#.'],
'5':['#####','#....','####.','....#','....#','#...#','.###.'],
'6':['.###.','#....','#....','####.','#...#','#...#','.###.'],
'7':['#####','....#','...#.','..#..','.#...','.#...','.#...'],
'8':['.###.','#...#','#...#','.###.','#...#','#...#','.###.'],
'9':['.###.','#...#','#...#','.####','....#','....#','.###.'],
'J':['..###','...#.','...#.','...#.','...#.','#..#.','.##..'],
'Q':['.###.','#...#','#...#','#...#','#.#.#','#..#.','.##.#'],
'K':['#...#','#..#.','#.#..','##...','#.#..','#..#.','#...#'],
'1':['.#.','##.','.#.','.#.','.#.','.#.','###'],      # "1" estreito p/ 10
'0':['.##.','#..#','#..#','#..#','#..#','#..#','.##.'],
}
RANKS = ['A','2','3','4','5','6','7','8','9','10','J','Q','K']

# ---- naipes procedurais -------------------------------------------------
def heart(u,v):
    def c(cx,cy,r): return (u-cx)**2+(v-cy)**2<=r*r
    if c(.28,.33,.27) or c(.72,.33,.27): return True
    # triangulo inferior
    if v>=.33 and v<=1.0:
        half=.5-.5*((v-.33)/.67)
        return abs(u-.5)<=half+0.0
    return False

def inside(suit,u,v):
    if suit==1:                                   # ouros
        return abs(u-.5)+abs(v-.5)<=.5
    if suit==2: return heart(u,v)
    if suit==3:                                   # espadas
        if v<.78 and heart(u,1-v/.78): return True
        return v>=.62 and abs(u-.5)<=.04+(v-.62)*.38
    if suit==0:                                   # paus
        def c(cx,cy,r): return (u-cx)**2+(v-cy)**2<=r*r
        if c(.5,.27,.235) or c(.25,.62,.235) or c(.75,.62,.235): return True
        return v>=.5 and abs(u-.5)<=.03+(v-.5)*.34
    return False

# Paus desenhado a mao (o procedural ficava parecendo uma seta com circulo)
CLUB={
 7:['..###..','..###..','.#####.','#######','#######','...#...','..###..'],
 11:['....###....','...#####...','...#####...','...#####...','.#########.','###########',
     '###########','###########','.###.#.###.','....###....','...#####...'],
}

_cache={}
def suit_mask(suit,n,flip=False):
    key=(suit,n,flip)
    if key in _cache: return _cache[key]
    if suit==0 and n in CLUB:
        m=list(reversed(CLUB[n])) if flip else CLUB[n]
        _cache[key]=m
        return m
    S=8; m=[]
    for py in range(n):
        row=''
        for px in range(n):
            hit=0
            for sy in range(S):
                for sx in range(S):
                    u=(px+(sx+.5)/S)/n; v=(py+(sy+.5)/S)/n
                    if flip: v=1-v
                    if inside(suit,u,v): hit+=1
            row+='#' if hit>=S*S*0.45 else '.'
        m.append(row)
    _cache[key]=m
    return m

def red(suit): return suit in (1,2)

class Cv:
    def __init__(s): s.p=[[G]*W for _ in range(H)]
    def put(s,x,y,c):
        if 0<=x<W and 0<=y<H: s.p[y][x]=c
    def mask(s,x,y,m,c):
        for j,row in enumerate(m):
            for i,ch in enumerate(row):
                if ch=='#': s.put(x+i,y+j,c)
    def rect(s,x0,y0,x1,y1,c,fill=None):
        for y in range(y0,y1+1):
            for x in range(x0,x1+1):
                edge = x in(x0,x1) or y in(y0,y1)
                if edge: s.put(x,y,c)
                elif fill is not None: s.put(x,y,fill)

def base_card(cv):
    cv.rect(1,0,31,39,BK,WH)
    for (x,y) in ((1,0),(31,0),(1,39),(31,39)): cv.put(x,y,G)
    for (x,y) in ((2,1),(30,1),(2,38),(30,38)): cv.put(x,y,LG)

BIG = {
  'A':['.....##......', '.....###.....', '....####.....', '....#####....', '....#.###....', '...#..###....', '...#..####...', '..##...###...', '..########...', '..#....####..', '.##.....###..', '.#......###..', '###....######'],
  '2':['#######..', '##...###.', '#....####', '......###', '......###', '.....###.', '.....###.', '....##...', '...##....', '..##....#', '.#......#', '#########', '#########'],
  '3':['########.', '##...###.', '#.....###', '......###', '.....###.', '...####..', '....####.', '......###', '......###', '......###', '#.....###', '##...####', '########.'],
  '4':['....####..', '....####..', '...#.###..', '..##.###..', '..#..###..', '.##..###..', '.#...###..', '##...###..', '##########', '##########', '.....###..', '.....###..', '...######.'],
  '5':['.#######.', '.#######.', '.#.......', '.#.......', '.#.###...', '.##..###.', '.....####', '......###', '......###', '......###', '#.....###', '##...###.', '#######..'],
  '6':['..#######', '.###...##', '.##......', '###......', '###.###..', '####.###.', '###...###', '###...###', '###...###', '###...###', '.##...###', '.###..###', '..######.'],
  '7':['#########', '#########', '#......##', '#......#.', '......##.', '......#..', '.....##..', '.....##..', '....##...', '....##...', '....#....', '...##....', '...#.....'],
  '8':['.#######.', '.##...###', '###...###', '###...###', '.##...###', '.###.###.', '.#######.', '###...###', '###...###', '###...###', '###...###', '###...###', '.#######.'],
  '9':['.######..', '.##...##.', '###...###', '###...###', '###...###', '###...###', '###...###', '.###.####', '...##.###', '......###', '#.....##.', '##...###.', '#######..'],
  'J':['..######', '...####.', '...####.', '...####.', '...####.', '...####.', '...####.', '...####.', '...####.', '...####.', '...####.', '...####.', '...####.', '...###..', '#..###..', '#..###..', '.###....'],
  'Q':['...#######..', '.###....###.', '.###....###.', '###......###', '###......###', '###......###', '###......###', '###......###', '###......###', '###......###', '.###....###.', '.###....###.', '...######...', '......##....', '.......###..', '........##..'],
  'K':['######..####..', '.###.....#....', '.###....#.....', '.###...#......', '.###..#.......', '.###.##.......', '.#######......', '.###.####.....', '.###..####....', '.###...###....', '.###....###...', '.###....####..', '######...#####'],
  '1':['..###...', '#####...', '#.###...', '..###...', '..###...', '..###...', '..###...', '..###...', '..###...', '..###...', '..###...', '..###...', '########'],
  '0':['..#####...', '.##...##..', '###...###.', '###...###.', '###...###.', '###...###.', '###...####', '###...###.', '###...###.', '###...###.', '###...###.', '.##...##..', '..#####...'],
}

def big_rank_bitmap(rank):
    if rank=='10':
        a,b=BIG['1'],BIG['0']; h=max(len(a),len(b))
        rows=[]
        for j in range(h):
            ra=a[j] if j<len(a) else '.'*len(a[0])
            rb=b[j] if j<len(b) else '.'*len(b[0])
            rows.append(ra+'..'+rb)
        return rows
    return BIG[rank]

def small_rank_bitmap(rank):
    if rank=='10':
        a,b=GL['1'],GL['0']
        return [a[j]+'.'+b[j] for j in range(7)]
    return GL[rank]

def face_card(rank,suit):
    """Carta no estilo minimalista: indice pequeno (rank+naipe) na faixa de cima,
    rank grande serifado e naipe grande no centro (como a imagem de referencia)."""
    cv=Cv(); base_card(cv)
    col = RD if red(suit) else BK
    # faixa superior: [rank][naipe] centralizados (visivel quando a carta esta sobreposta)
    sr=small_rank_bitmap(rank); sw=len(sr[0]); total=sw+2+7
    x0=16-total//2
    cv.mask(x0,1,sr,col)
    cv.mask(x0+sw+2,1,suit_mask(suit,7),col)
    # corpo: rank grande e naipe grande
    br=big_rank_bitmap(rank); bw=len(br[0])
    cv.mask(16-bw//2,10,br,col)
    cv.mask(11,27,suit_mask(suit,11),col)
    return cv

def back_card():
    cv=Cv(); base_card(cv)
    cv.rect(3,2,29,37,WH,BL)
    for y in range(3,37):
        for x in range(4,29):
            if (x+y)%6==0 or (x-y)%6==0: cv.put(x,y,LB)
    cv.rect(3,2,29,37,WH,None)
    return cv

def slot_card():
    cv=Cv()
    cv.rect(1,0,31,39,SL,None)
    for (x,y) in ((1,0),(31,0),(1,39),(31,39)): cv.put(x,y,G)
    return cv

# ---- montagem do tileset ------------------------------------------------
def tiles_of(cv):
    out=[]
    for ty in range(5):
        for tx in range(4):
            out.append(tuple(cv.p[ty*8+y][tx*8+x] for y in range(8) for x in range(8)))
    return out

def main():
    base=Image.open(BASE); bp=base.load()
    def base_tile(t):
        x0,y0=(t%16)*8,(t//16)*8
        return tuple(bp[x0+x,y0+y] for y in range(8) for x in range(8))
    tiles=[tuple([0]*64), base_tile(1)]               # 0 = vazio, 1 = textura
    lookup={tiles[0]:0}
    FONT=len(tiles)
    for t in range(64,128): tiles.append(base_tile(t))     # fonte ASCII 32..95
    for i,t in enumerate(tiles):
        lookup.setdefault(t,i)
    def add(t):
        if t not in lookup:
            lookup[t]=len(tiles); tiles.append(t)
        return lookup[t]
    maps={}
    for s in range(4):
        for r,rank in enumerate(RANKS):
            maps[s*13+r]=[add(t) for t in tiles_of(face_card(rank,s))]
    back=[add(t) for t in tiles_of(back_card())]
    slot=[add(t) for t in tiles_of(slot_card())]
    n=len(tiles)
    if n>1000: sys.exit('tiles demais: %d'%n)
    rows=(n+15)//16
    img=Image.new('P',(128,rows*8),0)
    pal=[]
    for c in PAL: pal+=list(c)
    pal+=[0]*(768-len(pal)); img.putpalette(pal)
    px=img.load()
    for i,t in enumerate(tiles):
        x0,y0=(i%16)*8,(i//16)*8
        for k,c in enumerate(t): px[x0+k%8,y0+k//8]=c
    img.save(os.path.join(ROOT,'gfx','tileset.png'))
    def w555(c): return (c[0]>>3)|((c[1]>>3)<<5)|((c[2]>>3)<<10)
    sel=[w555(c) for c in PAL]; sel[WH]=w555(SEL_WHITE)
    with open(os.path.join(ROOT,'src','cardgfx.h'),'w') as f:
        f.write('/* GERADO por tools/gen_gfx.py - nao edite */\n#ifndef CARDGFX_H\n#define CARDGFX_H\n#include <snes.h>\n\n'
                '#define TILE_FONT %d   /* ASCII 32..95 -> TILE_FONT + (c-32) */\n#define TILE_TEX  1\n#define CARD_TW 4\n#define CARD_TH 5\n#define PAL_SELECTED 1\n\n'
                '/* idx da carta = naipe*13 + (valor-1); naipe 0=paus 1=ouros 2=copas 3=espadas */\n'
                'extern const u16 card_map[52][20];\nextern const u16 back_map[20];\nextern const u16 slot_map[20];\nextern const u16 pal_selected[16];\n\n#endif\n'%FONT)
    def arr(a): return '{'+','.join(str(v) for v in a)+'}'
    with open(os.path.join(ROOT,'src','cardgfx.c'),'w') as f:
        f.write('/* GERADO por tools/gen_gfx.py - nao edite */\n#include "cardgfx.h"\n\nconst u16 card_map[52][20] = {\n')
        for i in range(52): f.write(arr(maps[i])+(',\n' if i<51 else '\n'))
        f.write('};\nconst u16 back_map[20] = '+arr(back)+';\nconst u16 slot_map[20] = '+arr(slot)+';\n')
        f.write('const u16 pal_selected[16] = '+arr(sel)+';\n')
    print('tiles unicos:',n,' fonte em',FONT,' bytes:',n*32)
    # preview
    return tiles,maps,back,slot,FONT

if __name__=='__main__':
    main()

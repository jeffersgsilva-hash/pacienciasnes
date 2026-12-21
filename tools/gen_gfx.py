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
       (240,190,140),(112,62,30),(142,18,30),(18,46,112)]
G,TX,WH,LG,BK,RD,BL,LB,GD,SL,CR,DG,SK,HR,DR,NV = range(16)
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


# ---- figuras da corte (Valete, Dama, Rei): pixel art original 18x20 -------------------
CW_, CH_ = 18, 20
def _poly(g, pts, c):
    from PIL import Image, ImageDraw
    im = Image.new('L', (CW_, CH_), 255); d = ImageDraw.Draw(im)
    d.polygon(pts, fill=c)
    px = im.load()
    for y in range(CH_):
        for x in range(CW_):
            if px[x,y] != 255: g[y][x] = px[x,y]
def _ell(g, cx, cy, rx, ry, c):
    for y in range(CH_):
        for x in range(CW_):
            if ((x-cx)/rx)**2 + ((y-cy)/ry)**2 <= 1.0: g[y][x] = c
def _rect(g, x0, y0, x1, y1, c):
    for y in range(y0, y1+1):
        for x in range(x0, x1+1):
            if 0 <= x < CW_ and 0 <= y < CH_: g[y][x] = c

def court_art(rank, suit):
    T = 255
    g = [[T]*CW_ for _ in range(CH_)]
    robe, shade = (DR if False else RD), DR
    if not red(suit): robe, shade = BL, NV
    if rank == 'Q':                                   # cabelo comprido atras
        _poly(g, [(3,4),(5,1),(13,1),(15,4),(16,15),(13,17),(5,17),(2,15)], HR)
    if rank == 'K':                                   # barba atras
        _ell(g, 9, 11, 5.2, 5.2, HR)
    # ombros / roupa
    _poly(g, [(1,19),(2,14),(6,12),(12,12),(16,14),(17,19)], robe)
    _poly(g, [(9,13),(14,13),(16,14),(17,19),(11,19)], shade)         # sombra do lado direito
    # gola dourada em V
    for i,(x,y) in enumerate([(6,13),(7,14),(8,15),(9,16),(10,15),(11,14),(12,13)]): g[y][x] = GD
    _rect(g, 2, 18, 15, 19, GD)                                       # barra dourada embaixo
    g[16][4] = GD; g[16][14] = GD
    # pescoco e rosto
    _rect(g, 8, 11, 10, 13, SK)
    _ell(g, 9, 8, 4.2, 4.8, SK)
    if rank == 'K':
        _rect(g, 6, 10, 12, 10, HR)                                   # bigode
        _ell(g, 9, 13, 3.2, 2.6, HR); g[12][8] = SK; g[12][9] = SK; g[12][10] = SK
    if rank == 'J':
        _rect(g, 4, 5, 5, 10, HR); _rect(g, 13, 5, 14, 10, HR)       # cabelo curto
    if rank == 'Q':
        _rect(g, 4, 5, 5, 12, HR); _rect(g, 13, 5, 14, 12, HR)
    # olhos e boca
    g[7][7] = BK; g[7][11] = BK
    if rank == 'K': pass
    else: _rect(g, 8, 10, 10, 10, DR)
    # coroa / chapeu
    if rank == 'K':
        _poly(g, [(4,5),(4,0),(6,3),(9,0),(12,3),(14,0),(14,5)], GD)
        _rect(g, 4, 5, 14, 5, DG); g[3][9] = RD; g[2][6] = WH; g[2][12] = WH
    elif rank == 'Q':
        _poly(g, [(5,4),(5,1),(7,3),(9,0),(11,3),(13,1),(13,4)], GD)
        _rect(g, 5, 4, 13, 4, DG); g[2][9] = RD
    else:                                                             # Valete: boina + pena
        _ell(g, 8, 3, 6.0, 2.6, robe); _rect(g, 4, 4, 13, 5, shade)
        _poly(g, [(12,3),(15,0),(17,0),(16,3),(14,5)], WH)
    # contorno preto
    out = [row[:] for row in g]
    for y in range(CH_):
        for x in range(CW_):
            if g[y][x] == T:
                for dx,dy in ((1,0),(-1,0),(0,1),(0,-1)):
                    nx,ny = x+dx,y+dy
                    if 0 <= nx < CW_ and 0 <= ny < CH_ and g[ny][nx] != T:
                        out[y][x] = BK; break
    return out

def draw_court(cv, rank, suit):
    cv.rect(6, 10, 25, 31, GD, CR)
    art = court_art(rank, suit)
    for y in range(CH_):
        for x in range(CW_):
            if art[y][x] != 255: cv.put(7+x, 11+y, art[y][x])
    cv.mask(13, 32, suit_mask(suit,7), RD if red(suit) else BK)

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
    if rank in ('J','Q','K'):
        draw_court(cv, rank, suit)
        return cv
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
    cv.rect(5,4,27,35,LB,None)                       # moldura interna
    # medalhao central em losango
    cx,cy=16,19
    for y in range(40):
        for x in range(32):
            d=abs(x-cx)+abs(y-cy)*0.8
            if d<=9.5: cv.put(x,y,BL)
    for y in range(40):
        for x in range(32):
            d=abs(x-cx)+abs(y-cy)*0.8
            if 8.3<d<=9.5: cv.put(x,y,WH)
            elif 5.2<d<=6.4: cv.put(x,y,LB)
            elif d<=2.0: cv.put(x,y,WH)
    return cv

def slot_card():
    cv=Cv()
    cv.rect(1,0,31,39,SL,None)
    for (x,y) in ((1,0),(31,0),(1,39),(31,39)): cv.put(x,y,G)
    return cv


# ---- cores do verso das cartas (indices 6 e 7 da paleta) ----------------------
BACKS = [('AZUL',(28,79,163),(74,134,232)),
         ('VERMELHO',(170,28,40),(236,96,104)),
         ('VERDE',(18,112,70),(92,196,128)),
         ('ROXO',(96,42,142),(172,112,216)),
         ('PRETO',(34,34,44),(104,104,126)),
         ('LARANJA',(196,84,10),(250,162,64))]

# ---- marcador do menu (esfera dourada, 2 quadros) ----------------------------
ORB = [['..BBBB..','.BYYYYB.','BYWWYYYB','BYWYYYDB','BYYYYYDB','BYYYYDDB','.BDDDDB.','..BBBB..'],
       ['..BBBB..','.BDDDDB.','BDYYDDDB','BDYDDDDB','BDDDDDDB','BDDDDDDB','.BDDDDB.','..BBBB..']]
ORBC = {'.':0,'B':BK,'Y':GD,'W':WH,'D':DG}
def orb_tile(rows):
    return tuple(ORBC[rows[y][x]] for y in range(8) for x in range(8))

# ---- logotipo PACIENCIA: letras 24x32 (3x4 tiles) com degrade dourado diagonal ----
TITLE_WORD = 'PACIENCIA'
TITLE_PAL = [(0,0,0),(48,22,0),(18,8,0),
             (160,105,0),(200,140,5),(235,180,20),(255,215,70),(255,242,160),(255,215,70),(235,180,20),(200,140,5),
             (255,250,215),(0,0,0),(0,0,0),(0,0,0),(0,0,0)]
CW,CH = 24,32
def title_masks():
    from PIL import ImageFont, ImageDraw
    fp = None
    for c in ('/usr/share/fonts/truetype/dejavu/DejaVuSerifCondensed-Bold.ttf',
              '/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf'):
        if os.path.exists(c): fp = c; break
    if fp is None: sys.exit('fonte serifada nao encontrada')
    f = ImageFont.truetype(fp, 240)
    capH = -f.getbbox('E', anchor='ls')[1]
    letters = sorted(set(TITLE_WORD))
    widest = max(f.getbbox(ch, anchor='ls')[2]-f.getbbox(ch, anchor='ls')[0] for ch in letters)
    GH, GW = 25.0, 19.0                         # altura e largura maxima do glifo (px)
    sy = GH/capH
    sx = min(sy*1.0, GW/widest)
    out = {}
    for ch in letters:
        big = Image.new('L', (400, 400), 0)
        d = ImageDraw.Draw(big)
        l,t,r,b = f.getbbox(ch, anchor='ls')
        d.text((200-(l+r)/2, 300), ch, font=f, fill=255, anchor='ls')
        w2, h2 = int(round(400*sx)), int(round(400*sy))
        sm = big.resize((w2, h2), Image.LANCZOS)
        # baseline do glifo em y = 300*sy ; alinha a linha de base em y=27 da celula
        base = 300*sy
        ox = CW//2 - w2//2 - 1
        oy = int(round(27 - base))
        m = [[False]*CW for _ in range(CH)]
        px = sm.load()
        for y in range(h2):
            for x in range(w2):
                if px[x,y] >= 128:
                    X, Y = x+ox, y+oy
                    if 0 <= X < CW and 0 <= Y < CH: m[Y][X] = True
        out[ch] = m
    return out

def title_cell(m, xw):
    def get(a,x,y): return 0 <= x < CW and 0 <= y < CH and a[y][x]
    ink = [[get(m,x,y) for x in range(CW)] for y in range(CH)]
    ol  = [[(not ink[y][x]) and any(get(m,x+dx,y+dy) for dx in (-1,0,1) for dy in (-1,0,1)) for x in range(CW)] for y in range(CH)]
    cell = [[0]*CW for _ in range(CH)]
    for y in range(CH):
        for x in range(CW):
            if get(ink,x-2,y-2) or get(ol,x-2,y-2): cell[y][x] = 2
    for y in range(CH):
        for x in range(CW):
            if ol[y][x]: cell[y][x] = 1
            elif ink[y][x]:
                cell[y][x] = 3 + ((xw+x) + 2*y)//8 % 8
                if (not get(ink,x,y-1)) or (not get(ink,x-1,y)): cell[y][x] = 11
    return cell

def cell_tiles(cell):
    out = []
    for ty in range(CH//8):
        for tx in range(CW//8):
            out.append(tuple(cell[ty*8+y][tx*8+x] for y in range(8) for x in range(8)))
    return out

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
    MARK=len(tiles)
    for r in ORB: tiles.append(orb_tile(r))
    masks=title_masks()
    tmap=[]
    for i,chh in enumerate(TITLE_WORD):
        tmap.append([add(t) for t in cell_tiles(title_cell(masks[chh], i*CW))])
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
                '#define TILE_FONT %d   /* ASCII 32..95 -> TILE_FONT + (c-32) */\n#define TILE_TEX  1\n#define CARD_TW 4\n#define CARD_TH 5\n#define PAL_SELECTED 1\n#define TILE_MARK %d   /* 2 quadros da esfera */\n#define TITLE_N 9\n#define TITLE_TW 3\n#define TITLE_TH 4\n#define NUM_BACKS 6\n#define PAL_BACK0 2    /* verso k usa a paleta 2+k */\n\n'
                '/* idx da carta = naipe*13 + (valor-1); naipe 0=paus 1=ouros 2=copas 3=espadas */\n'
                'extern const u16 card_map[52][20];\nextern const u16 back_map[20];\nextern const u16 slot_map[20];\nextern const u16 pal_selected[16];\nextern const u16 pal_back[6][16];\nextern const u16 pal_title[16];\nextern const u16 title_map[9][12];\n\n#endif\n'%(FONT,MARK))
    def arr(a): return '{'+','.join(str(v) for v in a)+'}'
    with open(os.path.join(ROOT,'src','cardgfx.c'),'w') as f:
        f.write('/* GERADO por tools/gen_gfx.py - nao edite */\n#include "cardgfx.h"\n\nconst u16 card_map[52][20] = {\n')
        for i in range(52): f.write(arr(maps[i])+(',\n' if i<51 else '\n'))
        f.write('};\nconst u16 back_map[20] = '+arr(back)+';\nconst u16 slot_map[20] = '+arr(slot)+';\n')
        f.write('const u16 pal_selected[16] = '+arr(sel)+';\n')
        f.write('const u16 pal_back[6][16] = {\n')
        for k,(nm,c1,c2) in enumerate(BACKS):
            pp=list(PAL); pp[BL]=c1; pp[LB]=c2
            f.write(arr([w555(c) for c in pp])+(',\n' if k<5 else '\n'))
        f.write('};\nconst u16 pal_title[16] = '+arr([w555(c) for c in TITLE_PAL])+';\n')
        f.write('const u16 title_map[9][12] = {\n')
        for i in range(9): f.write(arr(tmap[i])+(',\n' if i<8 else '\n'))
        f.write('};\n')
    print('tiles unicos:',n,' fonte em',FONT,' bytes:',n*32)
    # preview
    return tiles,maps,back,slot,FONT

if __name__=='__main__':
    main()

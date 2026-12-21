#!/usr/bin/env python3
"""Gera as faixas extras de musica (music/*.it + previas mp3) usando o mesmo motor de gen_music.py.
Faixa 1 (bar.it, blues) vem de gen_music.py e NAO e alterada aqui.
Uso (na raiz do projeto):  python3 tools/gen_music.py && python3 tools/gen_tracks.py
"""
import os, sys, random
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_music as gm

OUT = gm.OUT
# ---- amostras extras: 7 = vibrafone, 8 = flauta suave ----------------------------
VIBES = gm.cyc([(1,0),(0.08,0.2),(0.30,0.0),(0.04,0.0)])
FLUTE = gm.cyc([(1,0),(0.18,0.4),(0.05,0.9)])
SAMPLES2 = list(gm.SAMPLES) + [('vibra', gm.to16(VIBES), True, gm.C5), ('flauta', gm.to16(FLUTE), True, gm.C5)]
ENV2 = dict(gm.ENV)
ENV2[7] = [(64,0),(50,6),(24,40),(10,90),(0,160)]
ENV2[8] = [(20,0),(64,5),(58,30),(40,60),(0,100)]
IV2 = dict(gm.INST_VOL); IV2[7] = 46; IV2[8] = 42

CH_INT = {'maj7':[0,4,7,11], 'm7':[0,3,7,10], '7':[0,4,7,10], 'm7b5':[0,3,6,10]}
SCALE  = {'maj7':[0,2,4,5,7,9,11], 'm7':[0,2,3,5,7,9,10], '7':[0,2,4,5,7,9,10], 'm7b5':[0,1,3,5,6,8,10]}
NAMES = {'C':0,'D':2,'E':4,'F':5,'G':7,'A':9,'B':11}
def chord(s):                       # 'Dm7' -> (2,'m7'); 'Bb7' -> (10,'7')
    r = NAMES[s[0]]; i = 1
    if len(s) > 1 and s[1] == 'b': r = (r-1) % 12; i = 2
    elif len(s) > 1 and s[1] == '#': r = (r+1) % 12; i = 2
    q = s[i:] or '7'
    return r, q
def nearest(pc, lo): return lo + ((pc - lo) % 12)

def make_track(spec):
    rpb, bpb = spec['rpb'], spec['beats']; rpbar = rpb*bpb; bars_pat = 4
    prog = [chord(c) for c in spec['prog']]
    rng = random.Random(spec['seed'])
    pats = []
    nbars = len(prog)
    last_note = 72
    for chorus in range(2):
        for p in range(nbars // bars_pat):
            d = {}
            for bar in range(bars_pat):
                bi = p*bars_pat + bar; r0 = bar*rpbar
                root, q = prog[bi]; nroot, nq = prog[(bi+1) % nbars]
                ints = CH_INT[q]
                # ---- baixo
                b0 = nearest(root, 31)
                st = spec['bass']
                if st == 'walk':
                    nxt = nearest(nroot, 31)
                    line = [b0, b0+ints[1], b0+ints[2], nxt-1 if bi % 2 == 0 else nxt+1]
                    for beat, n in enumerate(line): d[(r0+beat*rpb, 0)] = (n, 2, 52)
                elif st == 'bossa':
                    for row, n in ((0,b0),(3,b0+7),(4,b0),(7,b0+7)): d[(r0+row,0)] = (n, 2, 50 if row in (0,4) else 40)
                elif st == 'half':
                    d[(r0,0)] = (b0, 2, 52); d[(r0+4,0)] = (b0+7, 2, 42)
                elif st == 'waltz':
                    d[(r0,0)] = (b0, 2, 54); d[(r0+4,0)] = (b0+7, 2, 40)
                # ---- acompanhamento (3a e 7a) em 2 vozes
                tr = nearest((root+ints[1]) % 12, 52); sv = nearest((root+ints[3]) % 12, 58)
                if sv <= tr: sv += 12
                if sv - tr > 12: sv -= 12
                cs = spec['comp']
                if cs == 'green':
                    for beat in range(bpb): d[(r0+beat*rpb,1)] = (tr+12, 1, 22); d[(r0+beat*rpb,2)] = (sv+12, 1, 22)
                elif cs == 'bossa':
                    for row in (0,3,6): d[(r0+row,1)] = (tr+12, 1, 34); d[(r0+row,2)] = (sv+12, 1, 34)
                elif cs == 'arp':
                    fifth = nearest((root+ints[2]) % 12, 55)
                    d[(r0,1)] = (tr+12, 1, 34); d[(r0+2,2)] = (fifth+12, 1, 30)
                    d[(r0+4,1)] = (sv+12, 1, 32); d[(r0+6,2)] = (fifth+24, 1, 24)
                elif cs == 'waltz':
                    for row in (2,4): d[(r0+row,1)] = (tr+12, 1, 32); d[(r0+row,2)] = (sv+12, 1, 32)
                # ---- bateria
                ds = spec['drums']
                if ds == 'swing':
                    for beat in range(4): d[(r0+beat*rpb,4)] = (60, 4, 14)
                    for row in (3,9): d[(r0+row,4)] = (60, 5, 20)
                    for row in (0,3,5,6,9,11): d[(r0+row,5)] = (60, 6, 24 if row % 3 == 0 else 16)
                elif ds == 'bossa':
                    for row in (0,4): d[(r0+row,4)] = (60, 4, 30)
                    for row in (3,7): d[(r0+row,4)] = (60, 4, 18)
                    for row in range(8): d[(r0+row,5)] = (60, 6, 20 if row % 2 == 0 else 12)
                    d[(r0+0,4)] = (60, 4, 30)
                elif ds == 'ballad':
                    d[(r0,4)] = (60, 4, 24)
                    for row in (2,6): d[(r0+row,4)] = (60, 5, 12)
                    for row in range(0,8,2): d[(r0+row,5)] = (60, 6, 12)
                elif ds == 'waltz':
                    d[(r0,4)] = (60, 4, 34)
                    for row in (2,4): d[(r0+row,4)] = (60, 5, 14)
                    for row in range(0,6,2): d[(r0+row,5)] = (60, 6, 14)
                # ---- melodia (so no segundo ciclo): notas do acorde nos tempos fortes, escala nos fracos
                if chorus == 1:
                    sc = SCALE[q]; tones = [(root+i) % 12 for i in ints]; scl = [(root+i) % 12 for i in sc]
                    motif = spec['motifs'][(bi + rng.randrange(2)) % len(spec['motifs'])]
                    if rng.random() < spec.get('rest', 0.18) and bar % 4 != 0:
                        motif = []
                    for row in motif:
                        pool = tones if row % rpb == 0 else scl
                        cands = [n for n in range(66, 85) if n % 12 in pool and abs(n-last_note) <= 5]
                        if not cands: cands = [n for n in range(66, 85) if n % 12 in pool]
                        n = min(cands, key=lambda x: (abs(x-last_note) + rng.random()*3))
                        last_note = n
                        d[(r0+row,3)] = (n, spec['lead'], 46)
                    if bar == bars_pat-1 and p == nbars//bars_pat - 1:   # fecha o ciclo na tonica
                        d[(r0+rpbar-rpb,3)] = (nearest(prog[0][0], 67), spec['lead'], 44)
            pats.append(d)
    return pats, rpbar*bars_pat

TRACKS = [
 dict(file='bossa', title=b'Bossa de Bar', rpb=2, beats=4, speed=13, tempo=125, seed=11,
      prog=['Cmaj7','Am7','Dm7','G7', 'Cmaj7','A7','Dm7','G7', 'Em7','A7','Dm7','G7', 'Cmaj7','Am7','Dm7','G7'],
      bass='bossa', comp='bossa', drums='bossa', lead=7,
      motifs=[[0,3,4,6],[0,2,3,7],[1,3,5,6],[0,4,7],[0,3,6,7]], rest=0.2),
 dict(file='balada', title=b'Balada Suave', rpb=2, beats=4, speed=18, tempo=125, seed=23,
      prog=['Am7','Dm7','G7','Cmaj7', 'Fmaj7','Bm7b5','E7','Am7', 'Dm7','G7','Cmaj7','Am7', 'Fmaj7','Bm7b5','E7','Am7'],
      bass='half', comp='arp', drums='ballad', lead=8,
      motifs=[[0,4],[0,3,6],[2,6],[0,4,7],[0,5]], rest=0.25),
 dict(file='swing', title=b'Swing Noturno', rpb=3, beats=4, speed=8, tempo=150, seed=37,
      prog=['Cmaj7','A7','Dm7','G7', 'Em7','A7','Dm7','G7', 'Cmaj7','C7','Fmaj7','Dm7', 'Em7','A7','Dm7','G7'],
      bass='walk', comp='green', drums='swing', lead=3,
      motifs=[[0,2,3,6,8,9],[0,3,5,6,9],[2,3,6,9,11],[0,3,6,9],[0,2,3,5,6]], rest=0.15),
 dict(file='valsa', title=b'Valsa de Salao', rpb=2, beats=3, speed=15, tempo=125, seed=51,
      prog=['Cmaj7','Am7','Fmaj7','G7', 'Cmaj7','Am7','Dm7','G7', 'Em7','Am7','Dm7','G7', 'Fmaj7','Dm7','G7','Cmaj7'],
      bass='waltz', comp='waltz', drums='waltz', lead=7,
      motifs=[[0,2,4],[0,3,4],[0,4],[1,2,4,5],[0,2,5]], rest=0.2),
]

if __name__ == '__main__':
    for t in TRACKS:
        pats, rows = make_track(t)
        path = os.path.join(OUT, t['file'] + '.it')
        size = gm.write_it(path, pats, ROWS=rows, SPEED=t['speed'], TEMPO=t['tempo'],
                           SAMPLES=SAMPLES2, ENV=ENV2, INST_VOL=IV2, title=t['title'])
        gm.preview(pats, os.path.join(OUT, 'preview_' + t['file'] + '.wav'), ROWS=rows, SPEED=t['speed'],
                   TEMPO=t['tempo'], SAMPLES=SAMPLES2, ENV=ENV2, INST_VOL=IV2)
        dur = len(pats)*rows*t['speed']*2.5/t['tempo']
        print('%-8s %6d bytes  %2d padroes  %.0fs' % (t['file'], size, len(pats), dur))

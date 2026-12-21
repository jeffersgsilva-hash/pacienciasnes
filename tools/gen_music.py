#!/usr/bin/env python3
"""Gera music/bar.it (blues de bar, estilo trilha de sinuca/lounge) e music/preview.wav.

Uso (na raiz do projeto):  python3 tools/gen_music.py
Requer numpy. O .it e convertido para o soundbank do SNES pelo smconv (Makefile).
Canais do modulo (6): 0 baixo | 1,2 piano eletrico | 3 melodia | 4 bumbo/caixa | 5 chimbal.
"""
import os, struct, math, wave
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'music')
os.makedirs(OUT, exist_ok=True)

N = 64                       # pontos do ciclo das formas de onda em loop
SPEED, TEMPO = 10, 125       # tempo 125 = padrao do IT (o SPC nao suporta tempo baixo); linha = 0,2 s (~100 BPM, 3 linhas por tempo = swing)
ROWS = 48                    # 4 compassos por padrao (4*4*3)

# ---------------------------------------------------------------- amostras
def cyc(harm):
    t = np.arange(N) / N
    w = sum(a * np.sin(2*math.pi*(k+1)*t + ph) for k,(a,ph) in enumerate(harm))
    w = w / np.max(np.abs(w))
    return w

def to16(w, g=0.9): return np.clip(np.round(w*g*32767), -32768, 32767).astype('<i2')

rng = np.random.RandomState(7)
def noise_hat(sr=12000, dur=0.07):
    n = int(sr*dur); x = rng.randn(n)
    x = np.diff(np.concatenate([[0], x]))              # passa-altas simples
    e = np.exp(-np.arange(n)/ (n*0.22)); x = x*e
    return x/np.max(np.abs(x)), sr
def noise_brush(sr=12000, dur=0.16):
    n = int(sr*dur); x = rng.randn(n)
    for _ in range(2): x = (x + np.concatenate([[0], x[:-1]]))/2   # tira o agudo
    x = x * (np.exp(-np.arange(n)/(n*0.3)) * (1 - np.exp(-np.arange(n)/12)))
    return x/np.max(np.abs(x)), sr
def kick(sr=8000, dur=0.16):
    n = int(sr*dur); t = np.arange(n)/sr
    f = 45 + 55*np.exp(-t*28); ph = 2*math.pi*np.cumsum(f)/sr
    x = np.sin(ph)*np.exp(-t*20)
    return x/np.max(np.abs(x)), sr

# (nome, dados16, loop?, c5speed)
EP   = cyc([(1,0),(0.34,0.3),(0.10,1.2),(0.05,0.0)])
BASS = cyc([(1,0),(0.55,0.0),(0.22,0.4),(0.08,0.0)])
LEAD = cyc([(1,0),(0.30,0.5),(0.16,1.0),(0.06,0.0)])
C5 = int(round(261.63*N))
h,hsr = noise_hat(); b,bsr = noise_brush(); k,ksr = kick()
SAMPLES = [  # 1: ep  2: baixo  3: melodia  4: bumbo  5: caixa(vassourinha)  6: chimbal
    ('ep',   to16(EP),   True,  C5),
    ('baixo',to16(BASS), True,  C5),
    ('lead', to16(LEAD), True,  C5),
    ('bumbo',to16(k,.95),False, ksr),
    ('caixa',to16(b,.8), False, bsr),
    ('chimb',to16(h,.7), False, hsr),
]
# envelope de volume por instrumento: lista de (valor 0..64, tick)
ENV = {
 1: [(64,0),(46,5),(22,28),(8,70),(0,120)],        # piano eletrico: ataque + queda
 2: [(64,0),(56,3),(26,18),(8,44),(0,70)],         # baixo acustico
 3: [(30,0),(64,4),(52,24),(34,50),(0,90)],        # melodia macia
}
INST_VOL = {1: 40, 2: 64, 3: 44, 4: 64, 5: 64, 6: 64}

# ---------------------------------------------------------------- musica
ROOTS = [0,5,0,0, 5,5,0,0, 7,5,0,7]          # blues de 12 compassos em Do
NOTE = {'C':0,'D':2,'E':4,'F':5,'G':7,'A':9,'B':11}
def bass_bar(i):
    r = ROOTS[i]; nxt = ROOTS[(i+1) % 12]
    base = 36 + (r if r <= 7 else r-12)      # Do2..
    if r == 9: base -= 12
    # caminhada: fundamental, 3a, 5a, 6a ; ultima nota aproxima a proxima fundamental
    n = [base, base+4, base+7, base+9]
    tgt = 36 + nxt
    n[3] = tgt - 1 if (i % 2 == 0) else tgt + 1
    return n
def comp_bar(i):                              # 3a e 7a do acorde (vozes guia), em duas vozes
    r = ROOTS[i]
    third = 60 + r + 4 - 12 + 12*(0)          # ~ Mi3..
    sev   = 60 + r + 10 - 12
    if sev > 66: sev -= 12; third -= 0
    a, b = 52 + r + 0, 58 + r
    # Do7: Mi3(52+?) -> usa Mi3 e Sib3 ; F7: La3, Mib4 ; G7: Si3, Fa4
    third = {0:64, 5:57, 7:59}[r] - 12 + 12 if r else 64
    return None
CHORDS = {0:(52,58), 5:(57,63), 7:(59,65)}    # (3a, 7a) de Do7 / Fa7 / Sol7 (notas MIDI)

MEL = {  # compasso -> [(linha, nota)]  (so no segundo chorus)
 0:[(0,67),(2,70),(3,72),(6,70),(9,67)],
 1:[(0,65),(3,68),(5,65),(6,63),(9,60)],
 2:[(0,63),(2,64),(3,67),(6,70),(9,67)],
 3:[(0,72),(3,70),(6,67)],
 4:[(0,72),(3,69),(5,72),(6,75),(9,72)],
 5:[(0,69),(3,65),(6,69),(8,72),(9,69)],
 6:[(0,67),(3,70),(6,72),(9,70)],
 7:[(0,67),(3,64),(6,60)],
 8:[(0,74),(3,71),(6,74),(8,77),(9,74)],
 9:[(0,72),(3,69),(6,65),(9,69)],
 10:[(0,67),(3,64),(5,67),(6,72),(9,70)],
 11:[(0,67),(3,66),(6,67),(9,71)],
}

def build():
    """devolve lista de padroes; cada padrao = dict {(linha,canal): (nota,inst,vol)}"""
    pats = []
    for chorus in range(2):
        for p in range(3):
            d = {}
            for bar in range(4):
                bi = p*4 + bar; r0 = bar*12
                # baixo: 4 semínimas
                for beat, n in enumerate(bass_bar(bi)):
                    d[(r0+beat*3, 0)] = (n, 2, 52)
                # piano: Charleston (tempo 1 e "e" do 2), vozes guia
                tr, sv = CHORDS[ROOTS[bi]]
                for row, v in ((0,40),(5,34)):
                    d[(r0+row,1)] = (tr+12, 1, v)
                    d[(r0+row,2)] = (sv+12, 1, v)
                if bar % 2 == 1:
                    d[(r0+11,1)] = (tr+12, 1, 26); d[(r0+11,2)] = (sv+12, 1, 26)
                # bateria
                for row in (0,6):  d[(r0+row,4)] = (60, 4, 44)
                for row in (3,9):  d[(r0+row,4)] = (60, 5, 30)
                d[(r0+11,4)] = (60, 5, 14) if bar % 2 else d.get((r0+11,4),(60,5,14))
                for beat in range(4):
                    d[(r0+beat*3,5)]   = (60, 6, 22 if beat % 2 == 0 else 28)
                    d[(r0+beat*3+2,5)] = (60, 6, 14)
                # melodia (so 2o chorus)
                if chorus == 1:
                    for row, n in MEL[bi]:
                        d[(r0+row,3)] = (n, 3, 46)
            pats.append(d)
    return pats

# ---------------------------------------------------------------- escrita .it
def pack_pattern(d, last, ROWS=ROWS):
    out = bytearray()
    for row in range(ROWS):
        for ch in range(6):
            ev = d.get((row,ch)); cmd = None
            if last and row == ROWS-1 and ch == 0:
                cmd = (2, 0)                      # Bxx: volta para a ordem 0 (loop)
            if ev is None and cmd is None: continue
            mask = 0; body = bytearray()
            if ev:
                note, inst, vol = ev
                mask |= 1|2|4; body += bytes([note, inst, min(vol,64)])
            if cmd:
                mask |= 8; body += bytes(cmd)
            out += bytes([(ch+1)|0x80, mask]) + body
        out.append(0)
    return bytes(out)

def write_it(path, pats, ROWS=ROWS, SPEED=SPEED, TEMPO=TEMPO, SAMPLES=SAMPLES, ENV=ENV, INST_VOL=INST_VOL, title=b'Paciencia Bar'):
    nord, nins, nsmp, npat = len(pats), len(SAMPLES), len(SAMPLES), len(pats)
    hdr_size = 192
    off_tables = hdr_size + nord
    p = off_tables + 4*(nins+nsmp+npat)
    ins_off = []; 
    for i in range(nins): ins_off.append(p); p += 554
    smp_off = []
    for i in range(nsmp): smp_off.append(p); p += 80
    data_off = []
    for (_,dat,_,_) in SAMPLES: data_off.append(p); p += len(dat)*2
    pat_blobs = [pack_pattern(d, i == npat-1, ROWS) for i,d in enumerate(pats)]
    pat_off = []
    for b in pat_blobs: pat_off.append(p); p += 8 + len(b)

    f = bytearray()
    f += b'IMPM' + title.ljust(26, b'\0') + b'\x04\x10'
    f += struct.pack('<HHHH', nord, nins, nsmp, npat)
    f += struct.pack('<HHHH', 0x0214, 0x0214, 0x000D, 0)      # estereo + instrumentos + slides lineares
    f += bytes([128, 90, SPEED, TEMPO, 128, 0]) + struct.pack('<HI', 0, 0) + b'\0\0\0\0'
    pans = [18, 42, 26, 40, 32, 36] + [32]*58
    f += bytes(pans) + bytes([64]*6 + [0]*58)
    assert len(f) == hdr_size
    f += bytes(range(nord))
    for o in ins_off + smp_off + pat_off: f += struct.pack('<I', o)
    # instrumentos
    for i in range(nins):
        n = i+1
        ins = bytearray()
        ins += b'IMPI' + b'\0'*12 + b'\0' + bytes([0,0,0]) + struct.pack('<H', 0)
        ins += bytes([0,60,128,32,0,0]) + struct.pack('<H', 0x0214) + bytes([1,0])
        ins += SAMPLES[i][0].encode().ljust(26, b'\0') + bytes([0,0,0xFF,0xFF]) + struct.pack('<H', 0)
        for note in range(120): ins += bytes([note, n])
        env = ENV.get(n)
        if env:
            e = bytearray([1, len(env), 0,0,0,0])
            for v,t in env: e += struct.pack('<BH', v, t)
            e += b'\0'*(82-len(e))
        else:
            e = bytearray(82)
        ins += e + bytearray(82) + bytearray(82) + b'\0\0\0\0'
        assert len(ins) == 554, len(ins)
        f += ins
    # cabecalhos de amostra
    for i,(nm,dat,loop,sp) in enumerate(SAMPLES):
        s = bytearray()
        s += b'IMPS' + b'\0'*12 + b'\0' + bytes([64, 0x03 | (0x10 if loop else 0), INST_VOL[i+1]])
        s += nm.encode().ljust(26, b'\0') + bytes([1, 0xFF])
        s += struct.pack('<IIIIIII', len(dat), 0, len(dat) if loop else 0, sp, 0, 0, data_off[i])
        s += bytes([0,0,0,0])
        assert len(s) == 80, len(s)
        f += s
    for (_,dat,_,_) in SAMPLES: f += dat.tobytes()
    for b in pat_blobs:
        f += struct.pack('<HH', len(b), ROWS) + b'\0\0\0\0' + b
    open(path, 'wb').write(f)
    return len(f)

# ---------------------------------------------------------------- pre-escuta (aproximada)
def preview(pats, path, sr=32000, ROWS=ROWS, SPEED=SPEED, TEMPO=TEMPO, SAMPLES=SAMPLES, ENV=ENV, INST_VOL=INST_VOL):
    rowdur = SPEED*2.5/TEMPO
    total = len(pats)*ROWS*rowdur + 2
    mix = np.zeros(int(total*sr)); 
    tick = 2.5/TEMPO
    for pi,d in enumerate(pats):
        for (row,ch),(note,inst,vol) in d.items():
            t0 = (pi*ROWS+row)*rowdur
            nm,dat,loop,sp = SAMPLES[inst-1]
            x = dat.astype(float)/32768
            rate = sp * 2**((note-60)/12)
            if loop:
                dur = 1.6 if inst != 2 else 0.9
                n = int(dur*sr); idx = (np.arange(n)*rate/sr) % len(x)
                y = np.interp(idx, np.arange(len(x)), x, period=len(x))
                env = ENV[inst]; tt = np.arange(n)/sr/tick
                y *= np.interp(tt, [t for v,t in env], [v/64 for v,t in env])
            else:
                n = int(len(x)*sr/rate); idx = np.arange(n)*rate/sr
                y = np.interp(idx, np.arange(len(x)), x)
            y *= vol/64 * INST_VOL[inst]/64
            s = int(t0*sr); mix[s:s+len(y)] += y[:len(mix)-s]
    mix /= max(1e-9, np.max(np.abs(mix))); mix *= 0.8
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr)
        w.writeframes((mix*32767).astype('<i2').tobytes())

if __name__ == '__main__':
    pats = build()
    size = write_it(os.path.join(OUT, 'bar.it'), pats)
    preview(pats, os.path.join(OUT, 'preview.wav'))
    print('bar.it', size, 'bytes;', len(pats), 'padroes;', 'duracao %.1fs' % (len(pats)*ROWS*SPEED*2.5/TEMPO))

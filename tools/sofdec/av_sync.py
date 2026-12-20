#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Sitúa el audio ADX de un SFD en el volcado de audio del juego (tiempo emulado).

Uso: python3 -I tools/sofdec/av_sync.py <iso> <entrada de poq_adx_usa.afs> <dsp.wav>
         [--win 5] [--hz 200]

Decodifica el ADX del stream 0xC0 del SFD (ADX tipo 3, sin cifrar), saca la envolvente
(valor absoluto medio, mono) a --hz puntos por segundo y, para cada ventana de --win
segundos de la pista, busca el desplazamiento del volcado `dsp.wav` de Dolphin (bench.py
--dump-audio, en tiempo emulado) con mayor correlación. Si el audio suena a su ritmo,
`t_volcado - t_pista` es constante: es el instante emulado en que empezó a sonar.

ADX: bloques de 18 bytes por canal (escala de 16 bits y 32 muestras de 4 bits) con
predicción de segundo orden; coeficientes a partir de la frecuencia de corte de la cabecera
(algoritmo público, el de vgmstream y FFmpeg).
"""
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sfd  # noqa: E402


def adx_decode_env(a, hz):
    hoff = struct.unpack('>H', a[2:4])[0] + 4
    enc, bs, bits, ch = a[4], a[5], a[6], a[7]
    sr, ns = struct.unpack('>II', a[8:16])
    cutoff = struct.unpack('>H', a[16:18])[0]
    assert enc == 3 and bs == 18 and bits == 4 and a[0x13] == 0, 'ADX no soportado'
    x = math.sqrt(2.0) - math.cos(2.0 * math.pi * cutoff / sr)
    y = math.sqrt(2.0) - 1.0
    z = (x - math.sqrt((x + y) * (x - y))) / y
    c1 = int(z * 8192)
    c2 = int(z * z * -4096)
    hist = [[0, 0] for _ in range(ch)]
    step = sr // hz
    env, acc, cnt = [], 0, 0
    p = hoff
    done = 0
    while done < ns and p + 18 * ch <= len(a):
        blocks = []
        for c in range(ch):
            b = a[p:p + 18]
            p += 18
            scale = struct.unpack('>H', b[:2])[0] + 1
            h1, h2 = hist[c]
            out = []
            for i in range(32):
                nib = (b[2 + i // 2] >> (4 if i % 2 == 0 else 0)) & 15
                if nib >= 8:
                    nib -= 16
                s = nib * scale + ((c1 * h1 + c2 * h2) >> 12)
                s = max(-32768, min(32767, s))
                h2, h1 = h1, s
                out.append(s)
            hist[c] = [h1, h2]
            blocks.append(out)
        for i in range(32):
            if done >= ns:
                break
            acc += sum(abs(blocks[c][i]) for c in range(ch)) / ch
            cnt += 1
            done += 1
            if cnt == step:
                env.append(acc / cnt)
                acc = cnt = 0
    return sr, ns, env


def wav_env(path, hz):
    d = open(path, 'rb').read()
    p = 12
    fmt = data = None
    while p < len(d):
        tag, n = struct.unpack('<4sI', d[p:p + 8])
        if tag == b'fmt ':
            fmt = struct.unpack('<HHIIHH', d[p + 8:p + 24])
        elif tag == b'data':
            data = d[p + 8:p + 8 + n]
        p += 8 + n + (n & 1)
    _, ch, sr, _, align, bits = fmt
    assert bits == 16
    n = len(data) // align
    step = sr // hz
    env = []
    for k in range(n // step):
        acc = 0
        base = k * step * align
        for i in range(0, step, 2):  # una de cada dos muestras basta para la envolvente
            for c in range(ch):
                acc += abs(struct.unpack_from('<h', data, base + i * align + 2 * c)[0])
        env.append(acc / ((step + 1) // 2 * ch))
    return sr, n / sr, env


def corr(a, b):
    n = len(a)
    ma, mb = sum(a) / n, sum(b) / n
    da = [x - ma for x in a]
    db = [x - mb for x in b]
    sa = math.sqrt(sum(x * x for x in da)) or 1
    sb = math.sqrt(sum(x * x for x in db)) or 1
    return sum(x * y for x, y in zip(da, db)) / (sa * sb)


def main():
    iso, idx, wav = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    win = float(sys.argv[sys.argv.index('--win') + 1]) if '--win' in sys.argv else 5.0
    hz = int(sys.argv[sys.argv.index('--hz') + 1]) if '--hz' in sys.argv else 200
    streams, _, _, _ = sfd.demux(sfd.read_entry(iso, 'poq_adx_usa.afs', idx))
    sr, ns, ea = adx_decode_env(bytes(streams[0xC0]), hz)
    wsr, wlen, ew = wav_env(wav, hz)
    print('pista ADX: %d Hz, %.2f s; volcado: %d Hz, %.2f s' % (sr, ns / sr, wsr, wlen))
    w = int(win * hz)
    offs = []
    prev = None
    for k in range(0, len(ea) - w, w):
        seg = ea[k:k + w]
        if max(seg) - min(seg) < 1:
            continue  # silencio
        # busca cerca del desplazamiento anterior si lo hay (más rápido y sin falsos picos)
        lo, hi = (0, len(ew) - w) if prev is None else (max(0, prev - 3 * hz), min(len(ew) - w, prev + 3 * hz))
        best, bj = -2, -1
        for j in range(lo, hi + 1):
            r = corr(seg, ew[k + j:k + j + w]) if k + j + w <= len(ew) else -2
            if r > best:
                best, bj = r, j
        if best < 0.8:
            print('  pista %6.2f s: sin coincidencia clara (r %.2f)' % (k / hz, best))
            continue
        prev = bj
        offs.append((k / hz, bj / hz, best))
        print('  pista %6.2f s -> volcado %6.2f s  inicio %.3f s  r %.3f' % (k / hz, (k + bj) / hz, bj / hz, best))
    if offs:
        o = [x[1] for x in offs]
        print('inicio del audio en el volcado: media %.3f s, mín %.3f, máx %.3f (%d ventanas)'
              % (sum(o) / len(o), min(o), max(o), len(o)))


if __name__ == '__main__':
    main()

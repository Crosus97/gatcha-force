#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""¿Se comporta igual el juego en dos ejecuciones? Compara dos report.json de bench.py
grabados con --trace (capturas) y --dump-audio.

- Pantallas: cada captura de A se empareja con la de B más cercana en fotogramas del juego
  (frame_count) y se mide la diferencia media de su firma de 32x24 en gris (0-255). También
  se listan los cortes de escena (salto grande entre capturas seguidas) de cada una.
- Audio: envolvente RMS del volcado de Dolphin (tiempo emulado, 100 puntos/s). Para cada
  ventana de 5 s se busca el desfase (±1 s) que mejor alinea A y B.
- Contadores del runtime al cerrar, por fotograma del juego.

Para saber qué es ruido, compara primero dos ejecuciones con la misma configuración.

  behavior.py A B
"""

import argparse
import json
import sys
from pathlib import Path


def load(p):
    p = Path(p)
    return json.loads((p / 'report.json' if p.is_dir() else p).read_text())


def sigdiff(x, y):
    a, b = bytes.fromhex(x), bytes.fromhex(y)
    return sum(abs(i - j) for i, j in zip(a, b)) / len(a)


def cuts(trace, threshold):
    out = []
    shots = [t for t in trace if 'sig' in t]
    for p, q in zip(shots, shots[1:]):
        d = sigdiff(p['sig'], q['sig'])
        if d >= threshold:
            out.append((q['frame_count'], round(d, 1)))
    return out


def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(round((len(v) - 1) * p / 100)))] if v else None


def best_lag(a, b, start, max_lag):
    """Desfase (en puntos) que mejor alinea a con b[start + i + lag]."""
    best = (None, -2.0)
    n = len(a)
    for lag in range(-max_lag, max_lag + 1):
        xs = [(a[i], b[start + i + lag]) for i in range(n) if 0 <= start + i + lag < len(b)]
        if len(xs) < n // 2:
            continue
        ma = sum(x for x, _ in xs) / len(xs)
        mb = sum(y for _, y in xs) / len(xs)
        cov = sum((x - ma) * (y - mb) for x, y in xs)
        va = sum((x - ma) ** 2 for x, _ in xs)
        vb = sum((y - mb) ** 2 for _, y in xs)
        if va == 0 or vb == 0:
            continue
        r = cov / (va * vb) ** 0.5
        if r > best[1]:
            best = (lag, r)
    return best


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('a')
    p.add_argument('b')
    p.add_argument('--cut', type=float, default=25, help='umbral de corte de escena')
    p.add_argument('--window', type=float, default=5, help='ventana de audio en s')
    args = p.parse_args(argv)
    a, b = load(args.a), load(args.b)
    print(f"A: {a['bench']['label']} {a['bench']['utc']}  ajustes {a.get('config', {}).get('game_ini_overrides')}")
    print(f"B: {b['bench']['label']} {b['bench']['utc']}  ajustes {b.get('config', {}).get('game_ini_overrides')}")

    # Pantallas
    ta = [t for t in a.get('trace', []) if 'sig' in t]
    tb = [t for t in b.get('trace', []) if 'sig' in t]
    if ta and tb:
        diffs, worst = [], []
        for t in ta:
            u = min(tb, key=lambda u: abs(u['frame_count'] - t['frame_count']))
            if abs(u['frame_count'] - t['frame_count']) > 15:
                continue
            d = sigdiff(t['sig'], u['sig'])
            diffs.append(d)
            worst.append((d, t['frame_count'], u['frame_count']))
        worst.sort(reverse=True)
        print(f"\nPantallas: {len(diffs)} parejas (A {len(ta)}, B {len(tb)} capturas, hasta el fotograma "
              f"{ta[-1]['frame_count']} / {tb[-1]['frame_count']})")
        print(f"  diferencia media {sum(diffs) / len(diffs):.2f}  p50 {pct(diffs, 50):.2f}  "
              f"p95 {pct(diffs, 95):.2f}  máx {max(diffs):.2f}  (0-255)")
        print('  peores: ' + ', '.join(f'{d:.1f} (f{fa}/f{fb})' for d, fa, fb in worst[:5]))
        ca, cb = cuts(ta, args.cut), cuts(tb, args.cut)
        print(f"  cortes A: {[f for f, _ in ca]}")
        print(f"  cortes B: {[f for f, _ in cb]}")
    else:
        print('\nPantallas: sin capturas (--trace) en alguna de las dos')

    # Audio
    for kind in sorted(set(a.get('audio', {})) | set(b.get('audio', {}))):
        ea, eb = a['audio'].get(kind), b['audio'].get(kind)
        if not ea or not eb or 'env' not in ea or 'env' not in eb:
            print(f'\nAudio {kind}: falta en alguna de las dos')
            continue
        hz = ea['hz']
        n = int(args.window * hz)
        common = min(len(ea['env']), len(eb['env']))
        print(f"\nAudio {kind}: {ea['rate']} Hz, {ea['seconds']} s / {eb['seconds']} s emulados"
              " (desfase > 0: B va por detrás)")
        lags = []
        for start in range(0, common - n + 1, n):
            wa = ea['env'][start:start + n]
            wb = eb['env'][start:start + n]
            if max(wa) < 50 and max(wb) < 50:
                lags.append((start / hz, None, None))
                continue
            lag, r = best_lag(wa, eb['env'], start, hz)
            lags.append((start / hz, None if lag is None else lag * 1000 / hz, r))
        for t, lag, r in lags:
            if lag is None:
                print(f'  {t:6.1f} s: silencio' if r is None else f'  {t:6.1f} s: sin correlación')
            else:
                print(f'  {t:6.1f} s: desfase {lag:+6.0f} ms  r={r:.3f}')

    # Contadores
    fa = int(a.get('final_status', {}).get('frame_count', 0) or 0)
    fb = int(b.get('final_status', {}).get('frame_count', 0) or 0)
    if fa and fb:
        print(f'\nContadores por fotograma del juego (A {fa}, B {fb} fotogramas):')
        for k in sorted(set(a['shutdown']) | set(b['shutdown'])):
            va, vb = int(a['shutdown'].get(k, 0)), int(b['shutdown'].get(k, 0))
            ra, rb = va / fa, vb / fb
            ratio = f'{rb / ra:6.3f}' if ra else '   —'
            print(f'  {k:16} {ra:14.1f} {rb:14.1f}  B/A {ratio}')
    return 0


if __name__ == '__main__':
    sys.exit(main())

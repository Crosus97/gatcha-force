#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compara dos report.json de tools/bench/bench.py (A = referencia, B = cambio).

Se niega a comparar cargas distintas (escenario, backend, resolución, límite de velocidad,
fotogramas) salvo con --force, y avisa si alguna ejecución no terminó o si la caché de
shaders estaba fría en una y caliente en la otra. Marca como regresión un empeoramiento por
encima de la tolerancia (por defecto 3 %).

  compare.py A/report.json B/report.json
  compare.py A B           (carpetas de ejecución)
"""

import argparse
import json
import sys
from pathlib import Path

# (clave, etiqueta, mejor si sube; None = informativo, nunca es regresión)
METRICS = [
    ('speed_avg', 'velocidad media', True),
    ('speed_p5', 'velocidad p5', True),
    ('time_below_95pct_speed', 'tiempo <95% velocidad', False),
    ('fps_avg', 'FPS medios', True),
    ('fps_1s_p5', 'FPS 1 s p5', True),
    ('fps_1s_min', 'FPS 1 s mín', True),
    ('frametime.avg_ms', 'frametime medio ms', False),
    ('frametime.p95_ms', 'frametime p95 ms', False),
    ('frametime.p99_ms', 'frametime p99 ms', False),
    ('vblank_time.p95_ms', 'VBlank p95 ms', False),
    ('process_cores_used', 'núcleos usados', None),
    ('cpu_core_max_avg_pct', 'núcleo más cargado %', None),
    ('gpu_busy_avg_pct', 'GPU ocupada %', None),
    ('apu_power_avg_w', 'potencia APU W', None),
    ('boot_s', 'arranque s', False),
]


def load(p):
    p = Path(p)
    return json.loads((p / 'report.json' if p.is_dir() else p).read_text())


def get(d, dotted):
    for k in dotted.split('.'):
        if not isinstance(d, dict):
            return None
        d = d.get(k)
    return d


def compare(a, b, tolerance):
    lines, problems, regressions = [], [], []
    for label, r in (('A', a), ('B', b)):
        if not r['summary'].get('complete'):
            problems.append(f"{label}: ejecución incompleta ({r['summary'].get('stop_reason')})")
    wa, wb = a['bench']['workload'], b['bench']['workload']
    # Versión 1 del benchmark: dual_core y bench_version iban en la carga.
    ignored = {'dual_core', 'bench_version'}
    for k in sorted((set(wa) | set(wb)) - ignored):
        if wa.get(k) != wb.get(k):
            problems.append(f'carga distinta en {k}: {wa.get(k)} != {wb.get(k)}')
    ca, cb = a['bench']['shader_cache_previous_runs'], b['bench']['shader_cache_previous_runs']
    if (ca == 0) != (cb == 0):
        problems.append(f'caché de shaders fría en una y caliente en otra ({ca} / {cb})')
    if a['system'].get('ac_online') != b['system'].get('ac_online'):
        problems.append('una ejecución a batería y otra conectada')

    lines.append(f"A: {a['bench']['label']} [{a['build']['variant']}] {a['bench']['utc']}")
    lines.append(f"B: {b['bench']['label']} [{b['build']['variant']}] {b['bench']['utc']}")
    cfg = lambda r: r.get('config', {}).get('game_ini_overrides') or (
        {'CPUThread': 'True'} if r['bench']['workload'].get('dual_core') else {})
    if cfg(a) != cfg(b) or a.get('config', {}).get('game_ini_release') != b.get('config', {}).get('game_ini_release'):
        lines.append(f"   ajustes: {cfg(a)} -> {cfg(b)}")
    for k in ('module_sha256', 'moderngekko_run_sha256'):
        if a['build'].get(k) != b['build'].get(k):
            lines.append(f"   {k}: {a['build'][k][:12]} -> {b['build'][k][:12]}")
    lines.append('')
    for key, name, higher_better in METRICS:
        va, vb = get(a['summary'], key), get(b['summary'], key)
        if va is None or vb is None:
            lines.append(f'{name:26} {va!s:>10} -> {vb!s:>10}')
            continue
        delta = vb - va
        rel = delta / va * 100 if va else 0.0
        worse = (delta < 0) if higher_better else (delta > 0)
        mark = ''
        if higher_better is not None and va and abs(rel) > tolerance * 100:
            mark = '  REGRESIÓN' if worse else '  mejora'
            if worse:
                regressions.append(name)
        lines.append(f'{name:26} {va:10.3f} -> {vb:10.3f}  {delta:+9.3f} ({rel:+6.1f}%){mark}')
    return lines, problems, regressions


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('a')
    p.add_argument('b')
    p.add_argument('--tolerance', type=float, default=0.03)
    p.add_argument('--force', action='store_true', help='comparar aunque la carga sea distinta')
    args = p.parse_args(argv)
    a, b = load(args.a), load(args.b)
    lines, problems, regressions = compare(a, b, args.tolerance)
    print('\n'.join(lines))
    for x in problems:
        print('AVISO: ' + x)
    if any(x.startswith('carga distinta') for x in problems) and not args.force:
        print('No comparables (usa --force para verlo igualmente).')
        return 2
    return 1 if regressions else 0


if __name__ == '__main__':
    sys.exit(main())

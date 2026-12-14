#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Benchmark de Gatcha Force: ejecuta el juego sin tocarlo durante N fotogramas de vídeo
emulados y guarda un report.json con velocidad emulada, FPS, tiempos por fotograma, CPU por
núcleo y por hilo, y GPU.

Pensado para la Steam Deck (lo lanza `make deck-bench`), pero funciona en cualquier Linux
con la release y un {data} preparado. Solo biblioteca estándar; nada que instalar.

Fuentes de cada dato:
- Velocidad emulada, FPS, VPS y fotogramas: el protocolo de automatización de ModernGekko
  (--automation-dir: status.txt cada 200 ms con `speed`, `fps`, `vps`, `frame_count`, y el
  comando `stop`). `speed` es el de Dolphin (PerformanceMetrics): ticks de CoreTiming
  emulados por segundo real, idle skipping incluido.
- Ciclos del código recompilado: la línea `[staticrecomp] shutdown: ... cycles=` al cerrar.
  Solo cuenta lo que carga el código nativo, así que es una cota inferior del tiempo emulado.
- CPU: /proc/stat (por núcleo), /proc/<pid>/task/*/stat (por hilo, con su nombre) y
  cpufreq. GPU: gpu_busy_percent, pp_dpm_sclk y hwmon de amdgpu.
- Tiempos por fotograma: el registro del propio Dolphin (GFX.ini, LogRenderTimeToFile):
  render_times.txt entre fotogramas presentados y vblank_times.txt entre VBlanks emulados.
  Dolphin los escribe al actualizar el OSD, así que con --graphics Null no hay (tampoco
  fps/vps en status.txt); frame_count y speed sí funcionan.
- Perfil (opcional, --perf): perf record del proceso, por hilo, biblioteca y símbolo.

La carga es la secuencia de arranque sin entrada: logos, intro y pantalla de título. Es
determinista en tiempo emulado; por eso el corte es por tiempo emulado (N fotogramas de
vídeo a 59,94 Hz), no por tiempo real.
"""

import argparse
import csv
import glob
import hashlib
import json
import os
import re
import signal
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

BENCH_VERSION = 1
VI_HZ = 59.94  # NTSC
GEKKO_HZ = 486e6
SAMPLE_S = 0.2


# --- utilidades ---------------------------------------------------------------

def read(path, default=None):
    try:
        with open(path) as f:
            return f.read()
    except OSError:
        return default


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def pct(values, p):
    if not values:
        return None
    v = sorted(values)
    k = (len(v) - 1) * p / 100
    lo, hi = int(k), min(int(k) + 1, len(v) - 1)
    return v[lo] + (v[hi] - v[lo]) * (k - lo)


def mean(values):
    return sum(values) / len(values) if values else None


def rnd(x, n=3):
    return None if x is None else round(x, n)


def set_ini(path, section, key, value):
    """Cambia una clave de un .ini sin tocar el resto."""
    lines = (read(path, '') or '').splitlines()
    out, in_section, done, seen = [], False, False, False
    for line in lines:
        s = line.strip()
        if s.startswith('['):
            if in_section and not done:
                out.append(f'{key} = {value}')
                done = True
            in_section = s == f'[{section}]'
            seen = seen or in_section
        elif in_section and re.match(rf'{re.escape(key)}\s*=', s):
            line, done = f'{key} = {value}', True
        out.append(line)
    if not done:
        if not seen:
            out.append(f'[{section}]')
        out.append(f'{key} = {value}')
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_text('\n'.join(out) + '\n')


# --- muestras del sistema -----------------------------------------------------

def cpu_times():
    cores = {}
    for line in (read('/proc/stat') or '').splitlines():
        if re.match(r'cpu\d+ ', line):
            name, *vals = line.split()
            vals = list(map(int, vals[:8]))
            cores[name] = (sum(vals), vals[3] + vals[4])  # total, idle+iowait
    return cores


def thread_times(pid):
    out = {}
    for stat in glob.glob(f'/proc/{pid}/task/*/stat'):
        text = read(stat)
        if not text:
            continue
        # comm va entre paréntesis y puede tener espacios.
        comm = text[text.index('(') + 1:text.rindex(')')]
        fields = text[text.rindex(')') + 2:].split()
        tid = int(stat.split('/')[4])
        out[tid] = (comm, int(fields[11]) + int(fields[12]), int(fields[36]))  # utime+stime, cpu
    return out


def find_amdgpu():
    for dev in sorted(glob.glob('/sys/class/drm/card*/device')):
        if os.path.basename(os.path.realpath(f'{dev}/driver')) == 'amdgpu':
            hw = glob.glob(f'{dev}/hwmon/hwmon*')
            return dev, hw[0] if hw else None
    return None, None


def hwmon_by_name(name):
    for h in glob.glob('/sys/class/hwmon/hwmon*'):
        if (read(f'{h}/name') or '').strip() == name:
            return h
    return None


class Sampler:
    def __init__(self):
        self.gpu_dev, self.gpu_hw = find_amdgpu()
        self.k10 = hwmon_by_name('k10temp')
        self.ncpu = os.cpu_count()

    def gpu(self):
        if not self.gpu_dev:
            return {}
        d = {}
        busy = read(f'{self.gpu_dev}/gpu_busy_percent')
        if busy is not None:
            d['gpu_busy'] = int(busy)
        for line in (read(f'{self.gpu_dev}/pp_dpm_sclk') or '').splitlines():
            if line.rstrip().endswith('*'):
                m = re.search(r'(\d+)\s*Mhz', line, re.I)
                if m:
                    d['sclk_mhz'] = int(m.group(1))
        if self.gpu_hw:
            for f, k, div in (('power1_average', 'power_w', 1e6), ('power1_input', 'power_w', 1e6),
                              ('temp1_input', 'gpu_temp_c', 1e3), ('freq1_input', 'sclk_mhz', 1e6)):
                v = read(f'{self.gpu_hw}/{f}')
                if v is not None and k not in d:
                    d[k] = int(v) / div
        return d

    def cpu_extra(self):
        d = {}
        freqs = []
        for i in range(self.ncpu):
            v = read(f'/sys/devices/system/cpu/cpu{i}/cpufreq/scaling_cur_freq')
            if v:
                freqs.append(int(v) / 1000)
        if freqs:
            d['cpu_mhz'] = freqs
        if self.k10:
            v = read(f'{self.k10}/temp1_input')
            if v:
                d['cpu_temp_c'] = int(v) / 1000
        return d


def system_info(sampler):
    info = {'kernel': os.uname().release, 'ncpu': os.cpu_count()}
    m = re.search(r'model name\s*:\s*(.*)', read('/proc/cpuinfo') or '')
    info['cpu'] = m.group(1) if m else None
    osr = read('/etc/os-release') or ''
    m = re.search(r'^PRETTY_NAME="?([^"\n]*)', osr, re.M)
    info['os'] = m.group(1) if m else None
    m = re.search(r'^VERSION_ID="?([^"\n]*)', osr, re.M)
    info['os_version'] = m.group(1) if m else None
    ac = [read(p, '').strip() for p in glob.glob('/sys/class/power_supply/*/online')]
    info['ac_online'] = ('1' in ac) if ac else None
    if sampler.gpu_dev:
        info['gpu_perf_level'] = (read(f'{sampler.gpu_dev}/power_dpm_force_performance_level') or '').strip()
    gov = read('/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor')
    info['cpu_governor'] = gov.strip() if gov else None
    if sampler.gpu_hw:
        cap = read(f'{sampler.gpu_hw}/power1_cap')
        info['ppt_cap_w'] = int(cap) / 1e6 if cap else None
    return info


# --- tiempos por fotograma (Dolphin) -------------------------------------------

def frame_times(path, wall):
    """Tiempos (ms) de un log de PerformanceTracker de Dolphin, hasta `wall` s acumulados."""
    out, total = [], 0.0
    for line in (read(path, '') or '').split():
        try:
            v = float(line)
        except ValueError:
            continue
        total += v / 1000
        if total > wall:
            break
        out.append(v)
    return out


def ft_stats(ft, budget_ms):
    if not ft:
        return None
    return {'frames': len(ft), 'avg_ms': rnd(mean(ft)), 'p50_ms': rnd(pct(ft, 50)),
            'p95_ms': rnd(pct(ft, 95)), 'p99_ms': rnd(pct(ft, 99)), 'max_ms': rnd(max(ft)),
            f'over_{budget_ms:g}ms': sum(1 for x in ft if x > budget_ms),
            'over_2x_budget': sum(1 for x in ft if x > 2 * budget_ms)}


# --- ejecución ----------------------------------------------------------------

def parse_status(text):
    d = {}
    for line in (text or '').splitlines():
        k, _, v = line.partition('=')
        d[k] = v
    return d


def run(args):
    app, data = Path(args.app).resolve(), Path(args.data).resolve()
    exe = app / 'gatcha-force'
    module = data / 'build' / 'gGG4E08_recomp.so'
    for p in (exe, module, data / 'game' / 'sys' / 'main.dol'):
        if not p.exists():
            sys.exit(f'bench: falta {p}')

    label = args.label or (f'{args.graphics}-{args.resolution}-x{args.speed_limit:g}'
                           + ('-dual' if args.dual_core else ''))
    stamp = datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ')
    run_dir = Path(args.out).resolve() / args.variant / f'{stamp}-{label}'
    auto_dir = run_dir / 'automation'
    (auto_dir / 'commands').mkdir(parents=True)

    # Carpeta de usuario propia del benchmark: no toca la del jugador. Se conserva entre
    # ejecuciones para que la caché de shaders de Dolphin esté caliente (warm = cuenta
    # cuántas ejecuciones previas había con la misma resolución y backend).
    user = data / 'bench-user'
    (user / 'Config').mkdir(parents=True, exist_ok=True)
    (user / 'config.ini').write_text(
        '# Escrito por tools/bench/bench.py\n[Video]\n'
        f'resolution={args.resolution}\nbackend={"Vulkan" if args.graphics == "Null" else args.graphics}\n'
        f'fullscreen={"true" if args.fullscreen else "false"}\nshow_fps_in_title=true\n'
        '[Netplay]\nnickname=Player\naddress=127.0.0.1\nport=2626\nbuffer=auto\n')
    set_ini(user / 'Config' / 'Dolphin.ini', 'Core', 'EmulationSpeed', f'{args.speed_limit:g}')
    # Doble núcleo de Dolphin: hilo de CPU emulada aparte del de GPU (FIFO de GX). Por
    # defecto está apagado en escritorio (MainSettings.cpp, DEFAULT_CPU_THREAD).
    set_ini(user / 'Config' / 'Dolphin.ini', 'Core', 'CPUThread', 'True' if args.dual_core else 'False')
    warm_file = user / 'bench-warm.json'
    warm = json.loads(read(warm_file, '{}') or '{}')
    warm_key = f'{args.graphics}-{args.resolution}'
    previous_runs = warm.get(warm_key, 0)

    # Tiempos por fotograma del propio Dolphin: Logs/render_times.txt (entre fotogramas
    # presentados) y Logs/vblank_times.txt (tiempo real entre VBlanks emulados).
    set_ini(user / 'Config' / 'GFX.ini', 'Settings', 'LogRenderTimeToFile', 'True')
    (user / 'Logs').mkdir(exist_ok=True)  # Dolphin no la crea al abrir el fichero
    for f in ('render_times.txt', 'vblank_times.txt'):
        (user / 'Logs' / f).unlink(missing_ok=True)
    env = dict(os.environ)
    env.pop('MANGOHUD', None)

    cmd = [str(exe), '--data', str(data), '--user-dir', str(user), '--graphics', args.graphics,
           '--automation-dir', str(auto_dir)]
    if args.mute:
        cmd.append('--mute')
    cmd += args.extra

    sampler = Sampler()
    sysinfo = system_info(sampler)
    log = open(run_dir / 'run.log', 'wb')
    t_launch = time.monotonic()
    proc = subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT, env=env,
                            start_new_session=True)
    print(f'bench: {label} pid={proc.pid} -> {run_dir}', flush=True)

    target_emu = args.frames / VI_HZ
    samples = []
    t0 = None
    emu = 0.0
    prev = None
    stop_sent = None
    reason = None
    boot_s = None
    perf_proc, perf_window = None, None
    status_path = auto_dir / 'status.txt'
    try:
        next_t = time.monotonic()
        while True:
            next_t += SAMPLE_S
            time.sleep(max(0, next_t - time.monotonic()))
            now = time.monotonic()
            if proc.poll() is not None:
                reason = reason or f'el proceso salió con {proc.returncode}'
                break
            st = parse_status(read(status_path))
            if t0 is None:
                if st.get('booted') == '1' and st.get('state') == 'running':
                    t0, boot_s = now, now - t_launch
                    prev = (now, cpu_times(), thread_times(proc.pid), int(st.get('frame_count', 0)))
                elif now - t_launch > args.timeout:
                    reason = 'no arrancó a tiempo'
                    break
                continue
            ct, tt, fc = cpu_times(), thread_times(proc.pid), int(st.get('frame_count', 0) or 0)
            dt = now - prev[0]
            speed = float(st.get('speed', 0) or 0)
            if stop_sent is None:
                emu += speed * dt
            cores = []
            for name in sorted(ct, key=lambda n: int(n[3:])):
                tot = ct[name][0] - prev[1][name][0]
                idle = ct[name][1] - prev[1][name][1]
                cores.append(rnd(100 * (1 - idle / tot), 1) if tot > 0 else 0.0)
            hz = os.sysconf('SC_CLK_TCK')
            threads = {}
            for tid, (comm, ticks, cpu) in tt.items():
                old = prev[2].get(tid)
                used = ticks - (old[1] if old else 0)
                threads[f'{comm}#{tid}'] = rnd(100 * used / hz / dt, 1)
            s = {'t': rnd(now - t0), 'dt': rnd(dt, 4), 'speed': speed,
                 'fps_status': float(st.get('fps', 0) or 0), 'vps': float(st.get('vps', 0) or 0),
                 'frame_count': fc, 'frames_in_dt': fc - prev[3],
                 'present_count': int(st.get('present_count', 0) or 0), 'emu_s': rnd(emu),
                 'cpu_core_pct': cores, 'threads_pct': threads}
            s.update(sampler.gpu())
            s.update(sampler.cpu_extra())
            samples.append(s)
            prev = (now, ct, tt, fc)
            if args.perf and perf_proc is None and now - t0 >= args.perf_start and stop_sent is None:
                perf_proc = subprocess.Popen(
                    ['perf', 'record', '-q', '-F', '999', '-e', 'cpu-clock:u', '-p', str(proc.pid),
                     '-o', str(run_dir / 'perf.data'), '--', 'sleep', str(args.perf)],
                    stdout=subprocess.DEVNULL, stderr=open(run_dir / 'perf-record.log', 'wb'))
                perf_window = (rnd(now - t0, 1), args.perf)
            if stop_sent is None and emu >= target_emu:
                reason = 'completo'
            elif stop_sent is None and now - t0 > args.timeout:
                reason = 'timeout'
            if reason and stop_sent is None:
                (auto_dir / 'commands' / '0001-stop.txt').write_text('command=stop\n')
                stop_sent = now
                t_end = now
            if stop_sent is not None:
                if now - stop_sent > 20:
                    os.killpg(proc.pid, signal.SIGINT)
                if now - stop_sent > 35:
                    os.killpg(proc.pid, signal.SIGKILL)
                    break
    finally:
        if proc.poll() is None:
            try:
                proc.wait(timeout=30)
            except subprocess.TimeoutExpired:
                os.killpg(proc.pid, signal.SIGKILL)
                proc.wait()
        log.close()
        if perf_proc is not None:
            perf_proc.wait()

    perf = None
    if perf_proc is not None and (run_dir / 'perf.data').exists():
        perf = {'window_s': perf_window}
        for name, sort in (('perf-comm-dso.txt', 'comm,dso'), ('perf-dso-sym.txt', 'dso,sym')):
            with open(run_dir / name, 'wb') as f:
                subprocess.run(['perf', 'report', '-i', str(run_dir / 'perf.data'), '--stdio',
                                '--no-children', '--sort', sort, '--percent-limit', '0.2'],
                               stdout=f, stderr=subprocess.DEVNULL)
        rows = []
        for line in (run_dir / 'perf-comm-dso.txt').read_text(errors='replace').splitlines():
            m = re.match(r'\s*([\d.]+)%\s+(.+?)\s{2,}(\S+)\s*$', line)
            if m:
                rows.append({'pct': float(m.group(1)), 'thread': m.group(2).strip(), 'dso': m.group(3)})
        perf['comm_dso'] = rows[:25]

    # Solo cuentan las muestras hasta que se manda stop.
    if stop_sent is not None:
        window = [s for s in samples if s['t'] <= t_end - t0 + 1e-6]
    else:
        window = samples
    wall = window[-1]['t'] if window else 0
    complete = reason == 'completo'

    text = (run_dir / 'run.log').read_text(errors='replace')
    m = re.search(r'\[staticrecomp\] shutdown: (.*)', text)
    shutdown = dict(kv.split('=') for kv in m.group(1).split()) if m else {}

    frames = sum(s['frames_in_dt'] for s in window)
    # FPS en ventanas de 1 s (5 muestras) para los "lows".
    fps_1s = []
    for i in range(0, len(window) - 4, 5):
        chunk = window[i:i + 5]
        fps_1s.append(sum(c['frames_in_dt'] for c in chunk) / sum(c['dt'] for c in chunk))
    speeds = [s['speed'] for s in window if s['speed'] > 0]

    ncores = len(window[0]['cpu_core_pct']) if window else 0
    core_avg = [rnd(mean([s['cpu_core_pct'][i] for s in window]), 1) for i in range(ncores)]
    thread_tot = {}
    for s in window:
        for k, v in s['threads_pct'].items():
            thread_tot[k] = thread_tot.get(k, 0) + v * s['dt']
    threads = sorted(((k, v / wall) for k, v in thread_tot.items()), key=lambda kv: -kv[1]) if wall else []
    proc_cores = sum(v for _, v in threads) / 100

    def series(key):
        return [s[key] for s in window if key in s]

    for f in ('render_times.txt', 'vblank_times.txt'):
        if (user / 'Logs' / f).exists():
            (run_dir / f).write_bytes((user / 'Logs' / f).read_bytes())
    frametime = ft_stats(frame_times(run_dir / 'render_times.txt', wall), 1000 / 60)
    vblank = ft_stats(frame_times(run_dir / 'vblank_times.txt', wall), 1000 / VI_HZ)

    cycles = int(shutdown['cycles']) if 'cycles' in shutdown else None
    summary = {
        'complete': complete, 'stop_reason': reason, 'exit_code': proc.returncode,
        'boot_s': rnd(boot_s, 2), 'wall_s': rnd(wall, 2),
        'emulated_s': rnd(window[-1]['emu_s'] if window else 0, 2),
        'speed_avg': rnd(window[-1]['emu_s'] / wall if wall else None),
        'speed_p5': rnd(pct(speeds, 5)), 'speed_p50': rnd(pct(speeds, 50)), 'speed_min': rnd(min(speeds) if speeds else None),
        'time_below_95pct_speed': rnd(sum(s['dt'] for s in window if s['speed'] < 0.95) / wall if wall else None),
        'vps_avg': rnd(mean(series('vps')), 2),
        # frame_count: fotogramas únicos del juego (copias a XFB), también con Null.
        'frames_presented': frames, 'fps_avg': rnd(frames / wall if wall else None, 2),
        'game_fps_per_emulated_s': rnd(frames / window[-1]['emu_s'], 2) if window and window[-1]['emu_s'] else None,
        'fps_1s_p5': rnd(pct(fps_1s, 5), 2), 'fps_1s_p50': rnd(pct(fps_1s, 50), 2), 'fps_1s_min': rnd(min(fps_1s) if fps_1s else None, 2),
        'frametime': frametime,  # entre fotogramas presentados (render_times.txt)
        'vblank_time': vblank,   # real entre VBlanks emulados (vblank_times.txt); 16,68 ms = 100 %
        'recomp_cycles': cycles,
        'recomp_emulated_s_lower_bound': rnd(cycles / GEKKO_HZ, 2) if cycles else None,
        'cpu_core_avg_pct': core_avg,
        'cpu_core_max_avg_pct': max(core_avg) if core_avg else None,
        'process_cores_used': rnd(proc_cores, 2),
        'threads_top_pct_of_core': [{'thread': k, 'pct': rnd(v, 1)} for k, v in threads[:10]],
        'cpu_mhz_avg': rnd(mean([mean(s['cpu_mhz']) for s in window if 'cpu_mhz' in s]), 0),
        'cpu_temp_max_c': max(series('cpu_temp_c'), default=None),
        'gpu_busy_avg_pct': rnd(mean(series('gpu_busy')), 1), 'gpu_busy_p95_pct': rnd(pct(series('gpu_busy'), 95), 1),
        'gpu_sclk_avg_mhz': rnd(mean(series('sclk_mhz')), 0), 'gpu_temp_max_c': max(series('gpu_temp_c'), default=None),
        'apu_power_avg_w': rnd(mean(series('power_w')), 2),
    }

    workload = {'scenario': 'arranque-sin-entrada', 'graphics': args.graphics,
                'resolution': args.resolution, 'speed_limit': args.speed_limit,
                'frames': args.frames, 'fullscreen': args.fullscreen, 'mute': args.mute,
                'dual_core': args.dual_core,
                'extra_args': args.extra, 'bench_version': BENCH_VERSION}
    build = {'variant': args.variant,
             'module_sha256': sha256(module),
             'moderngekko_run_sha256': sha256(app / 'bin' / 'moderngekko-run'),
             'prepared': read(data / 'build' / 'prepared.txt', '').strip()}
    report = {
        'bench': {'version': BENCH_VERSION, 'label': label, 'utc': stamp, 'command': cmd,
                  'workload': workload,
                  'workload_fingerprint': hashlib.sha256(json.dumps(workload, sort_keys=True).encode()).hexdigest()[:16],
                  'shader_cache_previous_runs': previous_runs},
        'build': build, 'system': sysinfo, 'summary': summary,
        'perf': perf, 'shutdown': shutdown, 'samples': samples,
    }
    (run_dir / 'report.json').write_text(json.dumps(report, indent=1))
    if complete:
        warm[warm_key] = previous_runs + 1
        warm_file.write_text(json.dumps(warm))

    print_summary(report, run_dir)
    return 0 if complete else 1


def print_summary(report, run_dir):
    s = report['summary']
    w = report['bench']['workload']
    print(f"\n== {report['bench']['label']} ({report['build']['variant']}) -> {run_dir}")
    print(f"   {w['graphics']} {w['resolution']} límite={w['speed_limit']:g} frames={w['frames']}  "
          f"{s['stop_reason']}  AC={report['system']['ac_online']}  caché previa={report['bench']['shader_cache_previous_runs']}")
    print(f"   velocidad media {s['speed_avg']}  p5 {s['speed_p5']}  <95%: {s['time_below_95pct_speed']}  "
          f"emulado {s['emulated_s']} s en {s['wall_s']} s  VPS {s['vps_avg']}")
    print(f"   FPS {s['fps_avg']}  (1 s: p5 {s['fps_1s_p5']}, min {s['fps_1s_min']})")
    for k, name in (('frametime', 'frametime'), ('vblank_time', 'VBlank')):
        f = s[k]
        if f:
            print(f"   {name}: avg {f['avg_ms']}  p50 {f['p50_ms']}  p95 {f['p95_ms']}  p99 {f['p99_ms']}  "
                  f"max {f['max_ms']} ms  ({f['frames']})")
    print(f"   CPU: proceso {s['process_cores_used']} núcleos; núcleos {s['cpu_core_avg_pct']}  {s['cpu_mhz_avg']} MHz")
    print('   hilos: ' + ', '.join(f"{t['thread']} {t['pct']}%" for t in s['threads_top_pct_of_core'][:5]))
    print(f"   GPU: busy {s['gpu_busy_avg_pct']}% (p95 {s['gpu_busy_p95_pct']})  {s['gpu_sclk_avg_mhz']} MHz  "
          f"APU {s['apu_power_avg_w']} W")
    if report.get('perf'):
        print('   perf (hilo / biblioteca): ' + ', '.join(
            f"{r['thread']}/{r['dso']} {r['pct']}%" for r in report['perf']['comm_dso'][:8]))


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--app', required=True, help='carpeta de la release (con gatcha-force)')
    p.add_argument('--data', required=True, help='{data} preparado')
    p.add_argument('--variant', default='base', help='nombre de la build del módulo')
    p.add_argument('--out', default='bench-results')
    p.add_argument('--label')
    p.add_argument('--graphics', default='Vulkan', choices=['Vulkan', 'OGL', 'Null'])
    p.add_argument('--resolution', default='1920x1080',
                   help='resolución interna de ModernGekko (config.ini); 1920x1080 = escala 3x, la que usa la instalación')
    p.add_argument('--speed-limit', type=float, default=1.0,
                   help='EmulationSpeed de Dolphin: 1 = normal, 0 = sin límite (mide el margen)')
    p.add_argument('--frames', type=int, default=3600, help='fotogramas de vídeo emulados (59,94/s)')
    p.add_argument('--timeout', type=float, default=300, help='segundos reales máximos')
    p.add_argument('--window', dest='fullscreen', action='store_false', help='en ventana (por defecto, pantalla completa)')
    p.add_argument('--dual-core', action='store_true', help='Dolphin en doble núcleo (CPUThread=True)')
    p.add_argument('--mute', action='store_true')
    p.add_argument('--perf', type=float, default=0, help='segundos de perf record (perfil por hilo, biblioteca y símbolo)')
    p.add_argument('--perf-start', type=float, default=15, help='segundo (real, desde el arranque) en que empieza perf')
    p.add_argument('extra', nargs='*', help='argumentos extra para moderngekko-run (tras --)')
    return run(p.parse_args(argv))


if __name__ == '__main__':
    sys.exit(main())

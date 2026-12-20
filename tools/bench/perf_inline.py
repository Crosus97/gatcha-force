# Perfil por líneas del módulo, atribución con los helpers en línea (docs/ANALISIS.md, "Vídeos
# Sofdec", perfil). Complementa a perf_attr.py, que solo atribuye a una función PowerPC las
# líneas que caen dentro de un chunk: aquí cada dirección se lleva al marco más externo de
# `addr2line -i`, que es la línea del chunk que llamó al helper en línea (cpu.h, types.h). Lo
# que no cae en ningún chunk (helpers fuera de línea: ppc_ps_add_op, ppc_psq_load...) se
# agrupa por la función C. Sin pila de llamadas no se sabe qué función PowerPC los llamó.
#
# Uso: python3 tools/bench/perf_inline.py <gGG4E08_recomp.so> <dir> <etiqueta>
#        <dir generated/chunks> <main.dol>
# - <dir>/<etiqueta>-va.txt: salida de perf_lines.py.
# - <dir generated/chunks>: el C de DolRecomp regenerado del mismo DOL, con las mismas opciones
#   que prepare (--cpu gekko --gamecube y --c-direct-calls salvo GATCHA_DIRECT_CALLS=0).
import sys, os, re, bisect, subprocess
from collections import Counter
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sdkmap'))
from funcs import functions
so, P, tag, CH, dol = sys.argv[1:6]
va = [l.split() for l in open(f'{P}/{tag}-va.txt')]
addrs = [a for _, a in va]
out = subprocess.run(['addr2line', '-i', '-f', '-a', '-e', so] + addrs, capture_output=True, text=True).stdout.splitlines()
groups = {}; cur = None
for l in out:
    if re.fullmatch(r'0x[0-9a-f]+', l): cur = int(l, 16); groups[cur] = []
    else: groups[cur].append(l)
fs, _ = functions(dol); starts = [a for a, _ in fs]
cache = {}
def ppc_of(fn, ln):
    if fn not in cache:
        m = []; last = None
        for line in open(os.path.join(CH, fn), errors='replace'):
            mm = re.match(r'\s*// ([0-9A-F]{8}):', line)
            if mm: last = int(mm.group(1), 16)
            m.append(last)
        cache[fn] = m
    m = cache[fn]
    return m[ln - 1] if 0 < ln <= len(m) else None
tot = 0; fun = Counter(); helper = Counter(); kind = Counter()
for n, a in va:
    n = int(n); tot += n
    g = groups.get(int(a, 16), [])
    pairs = list(zip(g[0::2], g[1::2]))  # (función, fichero:línea), del más interno al más externo
    if not pairs: kind['??'] += n; continue
    inner_fn, inner_loc = pairs[0]
    fn_out, loc_out = pairs[-1]
    f, _, ln = loc_out.rpartition(':'); ln = ln.split()[0]
    base = os.path.basename(f)
    if base.startswith('chunk_') and ln.isdigit():
        pa = ppc_of(base, int(ln))
        if pa is None: kind['switch/prólogo del chunk'] += n; continue
        fa = starts[bisect.bisect_right(starts, pa) - 1]
        fun[fa] += n
        kind['en un chunk (incluye helpers en línea)'] += n
        if len(pairs) > 1: helper['en línea: ' + inner_fn] += n
    else:
        kind['fuera de línea: ' + fn_out] += n
print('muestras', tot)
for k, v in kind.most_common(25): print('  %-60s %5.1f %%' % (k, 100 * v / tot))
print('funciones PowerPC (con sus helpers en línea):')
acc = 0
for a, v in fun.most_common(30):
    acc += v; print('  %08X %5.2f %%  (acumulado %5.1f %%)' % (a, 100 * v / tot, 100 * acc / tot))
print('zona CRI de vídeo (>= 8027B000):', '%.1f %%' % (100 * sum(v for a, v in fun.items() if a >= 0x8027B000) / tot))

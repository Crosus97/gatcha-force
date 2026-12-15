# Perfil por líneas del módulo: atribución a la instrucción PowerPC, a la función y a la zona
# del DOL (docs/ANALISIS.md, fase B, sección 6).
#
# Uso: python3 tools/bench/perf_attr.py <main.dol> <dir generated/chunks> <dir> <etiqueta>
#        [<mapa.json>]
# - <dir generated/chunks>: el C de DolRecomp regenerado a partir del mismo DOL con el que se
#   compiló el módulo (prepare lo borra al terminar).
# - <dir>/<etiqueta>-va.txt y -lines.txt: salida de perf_lines.py.
# - <mapa.json>: opcional, salida de tools/sdkmap/align.py, para poner nombre a las funciones.
import sys, re, json, bisect, os
from collections import Counter, defaultdict
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sdkmap'))
from funcs import functions
dol, CH, P, tag = sys.argv[1:5]
CH = os.path.join(CH, '')
fs, _ = functions(dol)
starts = [a for a, _ in fs]
names = {int(x['gf'], 16): x['name'] for x in json.load(open(sys.argv[5]))} if len(sys.argv) > 5 else {}
cache = {}
def chunkmap(fn):
    if fn in cache: return cache[fn]
    m = []; last = None; kind = 'pre'
    for line in open(CH + fn, errors='replace'):
        s = line.strip()
        mm = re.match(r'// ([0-9A-F]{8}):', s)
        if mm: last = int(mm.group(1), 16); kind = 'insn'
        elif s.startswith('case 0x') and 'goto' in s: kind = 'switch'
        elif s.startswith('switch'): kind = 'switch'
        m.append((kind, last))
    cache[fn] = m; return m
tot = 0; cat = Counter(); fun = Counter(); reg = Counter(); other = Counter()
va = [l.split() for l in open(f'{P}/{tag}-va.txt')]
lines = [l.strip() for l in open(f'{P}/{tag}-lines.txt')]
for (n, _), loc in zip(va, lines):
    n = int(n); tot += n
    f, _, ln = loc.rpartition(':')
    base = os.path.basename(f)
    if base.startswith('chunk_') and ln.isdigit():
        k, a = chunkmap(base)[int(ln) - 1] if int(ln) - 1 < len(chunkmap(base)) else ('?', None)
        if k == 'switch' or a is None: cat['despacho dentro del chunk (switch)'] += n; continue
        cat['instrucciones traducidas'] += n
        fa = starts[bisect.bisect_right(starts, a) - 1]
        fun[fa] += n
        r = ('juego' if fa < 0x801FF000 else 'SDK' if fa < 0x80223D00 else 'GX' if fa < 0x8022C2A0 else 'SDK' if fa < 0x8023D000 else 'HSD' if fa < 0x8025B000 else 'CRI y resto')
        reg[r] += n
    else:
        cat[base or loc] += n
print('muestras del módulo en el hilo del juego:', tot)
for k, v in cat.most_common(): print('  %-40s %5.1f %%' % (k, 100 * v / tot))
print('por zona (instrucciones):')
for k, v in reg.most_common(): print('  %-12s %5.1f %%' % (k, 100 * v / tot))
print('funciones más calientes:')
for a, v in fun.most_common(25): print('  %08X %-28s %5.2f %%' % (a, names.get(a, ''), 100 * v / tot))

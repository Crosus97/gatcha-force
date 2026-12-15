# Perfil por líneas del módulo, por tipo de código (docs/ANALISIS.md, fase B, sección 6).
#
# Uso: python3 tools/bench/perf_cat.py <dir> <etiqueta> [<etiqueta> ...]
# Lee <dir>/<etiqueta>-va.txt y <dir>/<etiqueta>-lines.txt, que genera perf_lines.py.
# Los rangos de líneas de cpu.h (170-300 y 395-404) son los de la cabecera que compila el
# módulo, lib/ModernGekko/vendor/dolphin/GXRuntime/include/core/cpu.h (dist/.../module/GXRuntime):
# si cambia, hay que revisarlos.
import sys, os, re
from collections import Counter
P = sys.argv[1]
for tag in sys.argv[2:]:
    va = [l.split() for l in open(f'{P}/{tag}-va.txt')]; lines = [l.strip() for l in open(f'{P}/{tag}-lines.txt')]
    c = Counter(); tot = 0
    for (n, _), loc in zip(va, lines):
        n = int(n); tot += n
        f, _, ln = loc.rpartition(':'); b = os.path.basename(f); ln = ln.split()[0] if ln else ''
        l = int(ln) if ln.isdigit() else -1
        if b == 'cpu.h' and 170 <= l <= 300: k = 'acceso a memoria (get_ram_ptr, reservas, diario)'
        elif b == 'cpu.h' and 395 <= l <= 404: k = 'comprobación de FP perezosa'
        elif b == 'cpu.h': k = 'cpu.h, otras líneas'
        elif b == 'types.h': k = 'bswap / lectura big-endian (types.h)'
        elif b.startswith('cpu_interpreter_float'): k = 'semántica de coma flotante (cpu_interpreter_float.c)'
        elif b in ('generated.h', 'module_export.c'): k = 'despacho entre chunks (generated.h, module_export.c)'
        elif b.startswith('chunk_'): k = 'código traducido + switch de despacho del chunk'
        else: k = b
        c[k] += n
    print('==', tag, tot)
    for k, v in c.most_common(): print('  %-55s %5.1f %%' % (k, 100 * v / tot))

import csv,os,sys
D=int(os.environ.get('DESDE','75'))
"""resumen.py CSV...: resumen del combate (lecturas 4400-5389, semilla 0x1234) de los CSV de --tiempos.
Si al lado hay un .txt de muestra.sh, saca también la potencia media de la APU (segundos 75 a 105; con --avance, DESDE=N)."""
for p in sys.argv[1:]:
    n = p.rsplit('/', 1)[-1].removesuffix('.csv')
    R=[r for r in csv.DictReader(open(p)) if r['instrucciones']]
    m=[r for r in R if 4400<=int(r['lectura'])<5390]
    if not m: print(n,'sin demo'); continue
    g=lambda k:sum(float(r[k]) for r in m)/len(m); o=sorted(float(r['ocupado']) for r in m)
    M=''
    try:
        T=[list(map(float,l.split())) for l in open(p.removesuffix('.csv') + '.txt')]; T=[t for t in T if D<=t[0]<=D+30]; W=sum(t[2] for t in T)/len(T)
        if len(T[0])>6: M=' GPU%%=%.0f VRAM=%.0f GTT=%.0f RSS=%.0f MB'%tuple(sum(t[i] for t in T)/len(T) for i in (3,6,7,8))
    except Exception: W=float('nan')
    print(f"{n:6} n={len(m)} fps={1000/g('ms'):.1f} GHz={g('ciclos')/g('cpu_hilo')/1e6:.2f} trabajo={g('ocupado'):.2f} p95={o[int(.95*len(o))]:.2f} cpu_hilo={g('cpu_hilo'):.2f} aurora={g('aurora'):.2f} gx={g('gx'):.2f} Minstr={g('instrucciones')/1e6:.1f} W={W:.1f} a2campos={sum(float(r['campos'])>=2 for r in m)}{M}")

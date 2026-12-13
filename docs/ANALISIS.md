# Análisis inicial

Fecha: 14/12/2026. Hecho sobre el dump propio del disco.

## Disco

| Campo | Valor |
|---|---|
| Fichero | `Gotcha Force (USA).iso`, 1.459.978.240 bytes |
| SHA-1 | `dfe963e5070b9bec02bbbefba3f038b04dac953e` |
| ID | `GG4E08`, revisión 0 |
| Nombre interno | `GotchaForceUsa` |

El FST solo tiene tres ficheros:

| Fichero | Tamaño | Contenido |
|---|---|---|
| `afs_data.afs` | 455.866.368 | Contenedor AFS de CRI, 2857 entradas (datos del juego) |
| `poq_adx_usa.afs` | 354.742.272 | Contenedor AFS, 2115 entradas (audio ADX) |
| `opening.bnr` | 6.496 | Banner del disco |

No hay módulos REL: todo el código está en `main.dol`
(3.888.928 bytes, SHA-1 `91b32873d62ae25c0a9b08d665e1e8c19ae38a5f`).

## main.dol

| Sección | Dirección | Tamaño |
|---|---|---|
| T0 | 0x80003100 | 0x24E0 |
| T1 | 0x800055E0 | 0x2AAB80 |
| D0 | 0x802B0160 | 0x20 |
| D1 | 0x802B0180 | 0x20 |
| D2 | 0x802B01A0 | 0xACC0 |
| D3 | 0x802BAE60 | 0xF42C0 |
| D4 | 0x804335A0 | 0x2B20 |
| D5 | 0x80436A20 | 0x6AE0 |
| BSS | 0x803AF140 | 0x8E3E8 |

Entry point: `0x80003154`.

## Librerías identificadas

Todas por cadenas presentes en el binario.

**Dolphin SDK de Nintendo.** Build del 17 de abril de 2003, versión `0x2301`
(OS, EXI, SI, DVD y el resto de módulos habituales).

**Middleware de CRI.** Builds del 6 de febrero de 2003:
- Audio: ADXT 8.57, ADXF 7.01, ADXGC 1.21.
- Ficheros: CVFS 2.33, GCCI 1.09.
- Vídeo Sofdec: MWSFD 2.62, SFD 1.842, MPV 1.840.

**HAL sysdolphin (HSD).** Es el motor de *Super Smash Bros. Melee*. El binario contiene
`sysdolphin_base_library`, `hsd_jobj`, `hsd_dobj`, `hsd_mobj`, `hsd_tobj`, `hsd_lobj`,
`hsd_cobj` y nombres de fuente como `jobj.c`, `dobj.c`, `mobj.c`, `fobj.c`, `robj.c`, `wobj.c`.

Contra la decompilación de Melee ([doldecomp/melee](https://github.com/doldecomp/melee),
`src/sysdolphin/baselib`): de 19 cadenas de aserción HSD extraídas del binario, 17 aparecen
literalmente en ese código, incluida la errata `pobj: unexected type`. Puede que la versión
de HSD no sea idéntica (Melee es de 2001), pero el código es muy cercano.

## Prueba de recompilación

DolRecomp, commit `02e27aca` (10/10/2026), gcc 11.4 en Linux x86_64:

```
dolrecomp --gamecube main.dol recomp
```

**T1:** 699.104 instrucciones decodificadas, 699.097 reconocidas, 7 marcadas como datos
embebidos, 0 desconocidas.

**T0:** 2360 instrucciones, de las que 719 se reconocen y 1641 se marcan como datos
embebidos. Es lo esperable en el código de arranque.

**Salida:** 172 ficheros C (169 MB en total). Los 172, más `generated.c`, compilan con
`gcc -O0` sin errores.

**Aviso de código automodificable:** 604 direcciones en `generated_smc.txt`. Por opcode:
- 504 `stw`, 68 `stb` y 28 `sth`: escrituras cuyo destino la herramienta no puede
  descartar que sea código.
- 4 `icbi`: invalidación de caché de instrucciones.

No indica que el juego genere código en tiempo de ejecución, pero hay que revisarlo.
Rangos destacados: 0x800C2DDC-0x800C2EDC y 0x80174DA0-0x80174E7C.

Esta prueba solo cubre la CPU. Todavía no se ha probado el pipeline completo con ModernGekko.

# Mapa del SDK de Gotcha Force para el runtime nativo (M0)

Funciones del SDK que sustituye el runtime en el M0, con su dirección en el DOL de Gotcha Force
(`GG4E08`) y las pruebas que la confirman. Método y reglas: `docs/RUNTIME-NATIVO.md`, sección 17.3.
Solo entran en el runtime las de estado **C**. Las demás se confirman antes de usarlas.

**Cómo se genera** (todo con el DOL que extrae `prepare` de la ISO del jugador):

```
python3 tools/sdkmap/confirma.py <main.dol> ~/.local/share/gatcha-force-dev/GALE01_symbols.txt \
    ~/.local/share/gatcha-force-dev/totaldb.dsy --md
```

- `main.dol` medido: sha256 `21454a8880c6254616662710d6ec626e43d853999da2cdfad700030960a94836`.
- `GALE01_symbols.txt`: de dónde sale y cómo se descarga, en `docs/RUNTIME-NATIVO.md`, 17.5.
- `totaldb.dsy` (Dolphin upstream, commit `b4b80e1`; descarga en `docs/RUNTIME-NATIVO.md`, 17.5):
  sha256 `09fb4a167946dbdfee5890c0f027e40b3eacbb6cc5ee9184adeb9d1a81c2c0aa`.
- Lista de funciones: `tools/sdkmap/GG4E08-m0.txt`. Bloques de la prueba de orden:
  `GG4E08-bloques.txt`. Cadenas: `GG4E08-cadenas.txt`. Traza: `GG4E08-traza.txt`.

**Pruebas:** 1 orden, 2 cadena, 3 hardware (registros o, en las funciones de caché, sus
instrucciones), 4 firma de Dolphin y 5 traza en ModernGekko. La traza solo cuenta donde hay otra
prueba en la misma dirección. Método completo y reglas de descarte: `docs/RUNTIME-NATIVO.md`,
17.3 y 17.9.

**Estados:** C = dos pruebas distintas en la misma dirección y ninguna en otra; 1 = una prueba;
N = ninguna; X = conflicto (pruebas en direcciones distintas, o la misma dirección con pruebas
para otro nombre). Las candidatas descartadas salen entre paréntesis, con el motivo.

**Resultado: 164 funciones. C 144, 1 16, N 4, X 0** (26-12-2026: `__AXOutNewFrame`, nueva para el
mezclador del M1, y `__AXOutInit`, `__AXOutInitDSP` y `AXRegisterCallback`, con traza; `AXInit` tiene
traza, pero ninguna otra prueba, así que sigue en N y no se sustituye; 25-12-2026: `PADRead`, nueva, con un bloque de orden nuevo
y traza; 24-12-2026: `__OSReadROM`, nueva en el paso 7
porque la llama `ReadFont` al iniciar la fuente, con la prueba de lectura de la ROM del IPL, aprobada
ese día, y traza (ver «Lectura de la ROM del IPL» más abajo); antes, `OSGetFontEncode` con la prueba
de codificación de fuente, aprobada ese día: lee solo `ntsc_j` de VI en NTSC, guarda y devuelve 0 o 1;
`GXSetGPMetric` y
`GXClearGPMetric`, que llama `GXInit` y no estaban en la lista, con un bloque de orden nuevo y la
prueba de registro exacto de `GXClearGPMetric`; `GXDrawDone`,
`GXSetDrawDoneCallback` y `VISetPreRetraceCallback` con traza, en una tercera ejecución que traza
también los callbacks que registra el juego; `OSSaveContext` y
`OSLoadContext`, para el cambio de FPU; `OSLoadContext` con la prueba de vuelta de excepción, que
exige que GPR, CR, LR, CTR, XER, SRR0 y SRR1 salgan de r3 en las posiciones de `OSContext.h`;
23-12-2026: `DVDInquiryAsync`, nueva en el paso 5, con firma y traza; antes, `OSInitAlarm` con la prueba de la excepción que instala; tras la prueba dinámica del 21-12-2026 era C 128, y antes, C 115, 1 29,
N 4, X 8). `OSGetResetCode` se añadió en el paso 3, cuando el arranque llegó a ella:
`ClearArena`, en `OSInit`, la llama en 801FEC50.

## Lectura de la ROM del IPL (`__OSReadROM`, 8020562C)

Prueba de hardware aprobada el 24-12-2026 (`reads_rom` en `tools/sdkmap/confirma.py`). La función
tiene que llamar solo a funciones de EXI ya confirmadas, en este orden: `EXILock` y `EXISelect`
con canal 0 y dispositivo 1 (ROM/RTC), un `EXIImm` de 4 bytes con la orden de dirección y un
`EXIDma` de lectura. Formato de la orden: desplazamiento << 6 (`EXI_DeviceIPL.h:42-59` de Dolphin).

La lectura de la SRAM hace la misma secuencia EXI en canal 0 y dispositivo 1, así que la prueba
exige además que la dirección y el búfer salgan de los argumentos y no de constantes:

| | `__OSReadROM` (8020562C) | Lectura de la SRAM en `__OSInitSram` (802050A4) |
|---|---|---|
| Orden del `EXIImm` | `r31 = r5` (8020563C); `rlwinm r0,r31,6,0,25` (8020569C), es decir, argumento r5 << 6; guardada en `20(r1)` (802056A0) y pasada a `EXIImm` | constante `0x20000100` (80205118-80205120) |
| Búfer y longitud del `EXIDma` | `r29 = r3`, `r30 = r4` (80205644-8020564C); `EXIDma(0, r29, r30, …)` (802056D4-802056D8) | constantes: 64 bytes (80205160) |
| `reads_rom` | la acepta | la rechaza: «EXIImm no escribe … desplazamiento << 6» y «EXIDma no lee r4 bytes en r3» |

Con la secuencia común, la prueba sola no separaría las dos funciones; con la condición de los
argumentos, solo `__OSReadROM` la pasa (comprobado con `confirma.py` sobre las dos direcciones).

Traza de ModernGekko (`tools/trazasdk`, criterio en `analiza.py`): 48 llamadas desde `ReadFont`
(80202B08), trozos de hasta 256 bytes seguidos de 0x1FCF00 a 0x1FFEFF (la fuente ANSI,
`EXI_DeviceIPL.cpp:130` de Dolphin), todas devuelven TRUE.

## Prueba dinámica (5)

Una ejecución de ModernGekko (solo como referencia) con el mod de `tools/trazasdk`, que anota
entradas, argumentos, retornos, memoria apuntada y el contenido de los búferes leídos en 51
direcciones: las candidatas de las funciones en estado 1, N o X, y algunas confirmadas para
emparejar. `tools/trazasdk/analiza.py` comprueba en cada función un comportamiento propio de su
firma (cabeceras del SDK de aurora) y solo da la prueba si todas las llamadas lo cumplen:

| Función | Lo que muestra la traza |
|---|---|
| `DVDOpen` | 94 llamadas: rutas de la FST, devuelve TRUE y deja el tamaño del fichero en `DVDFileInfo.length` |
| `DVDReadAsyncPrio` | 186 lecturas: los datos llegan después de volver y son, byte a byte, los del fichero de la ISO en ese desplazamiento |
| `DVDGetCommandBlockStatus` | devuelve el campo `state` del `DVDFileInfo` de una lectura en curso (BUSY y luego END) |
| `DVDInquiryAsync` | una llamada, desde `OSInit` (801FF15C): devuelve TRUE y deja el bloque con la orden 14 (`DVD_COMMAND_INQUIRY`), 32 bytes, el búfer y el callback recibidos (añadida el 23-12-2026, segunda ejecución) |
| `GXSetDrawDoneCallback`, `GXDrawDone` | registra el callback del juego (8025479C), que se ejecuta exactamente una vez dentro de cada `GXDrawDone` (400 de 400), desde el manejador de fin de dibujo (802274EC); tercera ejecución, 24-12-2026 |
| `VISetPreRetraceCallback` | registra el callback del juego (80254320), que se ejecuta 59,91 veces por segundo desde el manejador de retrazado (802107AC) |
| `DVDInit` | la primera llamada, desde `OSInit`, va antes de cualquier operación de disco |
| `__OSSetInterruptHandler` | 19 llamadas; cada una devuelve el manejador anterior; la 22 (botón de reset) recibe `__OSResetSWInterruptHandler` |
| `__OSUnlockSramEx` | cada llamada cierra un `__OSLockSramEx` |
| `OSCreateAlarm` | deja `handler` y `tag` a 0; esas alarmas llegan luego a `OSSetAlarm` |
| `SISetCommand` | canal 0 y orden `0x400300` (0x40 = `CMD_DIRECT` del mando en Dolphin) |

**Conflictos resueltos:**
- `DVDInit`: 8020D798 (firma, registros DI y traza). 8020D4FC se descarta porque la traza la
  identifica como `DVDReadAsyncPrio`, y 8020D5EC porque su cadena la identifica como `DVDReadPrio`.
- `DVDReadAsyncPrio`: 8020D4FC (orden, cadena, firma y traza). 8020D438 se descarta: solo tenía
  orden (`align.py`) y es una función que construye rutas (llama a 8020D2D8).
- `DVDReadPrio`: 8020D5EC queda con una prueba (la cadena). No aparece en la traza.
- `DCStoreRange` 80200660 (`dcbst` y `sc`) y `DCFlushRangeNoSync` 80200690 (`dcbf` sin `sc`), por
  sus instrucciones. La prueba de orden que ponía `DCFlushRangeNoSync` en 80200660 se descarta.
- `GXPokeDstAlpha` 8022732C (`PE_DSTALPHACONF`, `CC001004`), `GXPokeDither` 80227350 (bit 2 de
  `PE_ALPHACONF`, `dither` en `PixelEngine.h`) y `GXPokeZMode` 80227368 (`PE_ZCONF`). Se comprueba
  el registro exacto de cada una. El orden de `GXPokeDither` sale de un bloque acotado entre las
  otras dos, que tienen firma.

**Límites de la traza.** Que una función no aparezca no prueba que no se use: el JIT de Dolphin
puede seguir un `bl` y no pasar por el gancho (`SISetSamplingRate` no aparece, y `SIInit` la
llama). Funciones llamadas pero sin criterio propio que comprobar (`OSInitAlarm`,
`EXIGetState`, `VISetPreRetraceCallback`, `GXDrawDone`,
`GXSetDrawDoneCallback`, `AIRegisterDMACallback`, `DSPCheckInit`, `AXRegisterCallback`,
`ARRegisterDMACallback`): la traza no les da prueba.

## Sin localizar (N)

- `AXInit`, `AXInitEx`: candidatas 80216D98 (36 bytes, llama a 80216DBC) y 80216DBC (76 bytes,
  llama a `OSRegisterVersion` y a `__AXAllocInit`, `__AXVPBInit`, `__AXSPBInit`, `__AXAuxInit`…),
  justo antes de `__AXAllocInit`. Sin firma ni cadena. En la traza, 80216D98 se llama una vez,
  desde 800ECFC8; 80216DBC no aparece.
- `GXSetDrawSyncCallback`: candidata 80227388 (68 bytes, entre `GXPokeZMode` y
  `GXTokenInterruptHandler`). Melee no la tiene y su firma de 68 bytes sale en siete sitios. No
  aparece en la traza.
- `ARGetSize`: no aparece. En Melee va entre `ARInit` y `__ARHandler`, y en Gotcha Force esas
  dos son contiguas (802150CC + 196 = 80215190): probablemente no está en el DOL.

## Tabla

| Paso | Función | Dirección | Estado | Pruebas |
|---|---|---|---|---|
| 3 | `OSReport` | 802013F4 | C | orden (bloque OSReport…OSSetErrorHandler), firma de Dolphin |
| 3 | `OSPanic` | 80201474 | C | orden (bloque OSReport…OSSetErrorHandler), firma de Dolphin |
| 3 | `__OSInitAudioSystem` | 8020035C | C | orden (align.py), firma de Dolphin, registros CC005000 CC005004 CC005006 CC00500A |
| 3 | `__OSStopAudioSystem` | 80200518 | C | orden (align.py), firma de Dolphin, registros CC005000 CC005004 CC005006 CC00500A |
| 3 | `__OSInterruptInit` | 80203830 | C | orden (align.py), firma de Dolphin, registros CC003004 |
| 3 | `__OSSetInterruptHandler` | 80203800 | C | orden (align.py), traza: 19 llamadas; cada una devuelve el manejador anterior de esa interrupción; la 22 (__OS_INTERRUPT_PI_RSW) recibe 80204BA0, __OSResetSWInterruptHandler por orden |
| 3 | `__OSGetInterruptHandler` | 8020381C | 1 | orden (align.py) |
| 3 | `__OSMaskInterrupts` | 80203B7C | C | orden (align.py), firma de Dolphin |
| 3 | `__OSUnmaskInterrupts` | 80203C04 | C | orden (bloque OSDisableInterrupts…__OSDispatchInterrupt), firma de Dolphin |
| 3 | `__OSGetDIConfig` | 801FF59C | C | orden (bloque OSInit…DLInsert), registros CC006024 |
| 3 | `__OSInitMemoryProtection` | 80204204 | C | orden (align.py ¹), firma de Dolphin, registros CC004010 CC004020 CC004028 |
| 3 | `__OSInitSram` | 802050A4 | C | orden (align.py ¹), firma de Dolphin |
| 3 | `__OSLockSram` | 802051E0 | C | orden (align.py), firma de Dolphin |
| 3 | `__OSLockSramEx` | 8020523C | C | orden (align.py), firma de Dolphin |
| 3 | `__OSUnlockSram` | 802055D4 | 1 | orden (align.py) |
| 3 | `__OSUnlockSramEx` | 802055F8 | C | orden (align.py), traza: 12 llamadas, cada una tras un __OSLockSramEx que devolvió la SRAM, con commit 0/1, y devuelve TRUE |
| 3 | `__OSSyncSram` | 8020561C | 1 | orden (align.py) |
| 3 | `OSGetResetButtonState` | 80204C94 | C | orden (align.py ¹), firma de Dolphin, registros CC003000 |
| 3 | `OSGetResetCode` | 80204B70 | C | orden (bloque OSRegisterResetFunction…OSGetResetButtonState), registros CC003024 |
| 3 | `OSGetFontEncode` | 80202A60 | C | firma de Dolphin, lee solo el bit 1 (ntsc_j) de CC00206E si 0x800000CC es NTSC, guarda 0 o 1 en r13 y lo devuelve |
| 3 | `DCEnable` | 802005F0 | C | orden (align.py), registros SPR1008 |
| 3 | `DCInvalidateRange` | 80200604 | C | orden (bloque OSGetArenaHi…__OSCacheInit ¹), firma de Dolphin, instrucciones dcbi sin sc |
| 3 | `DCFlushRange` | 80200630 | C | orden (bloque OSGetArenaHi…__OSCacheInit ¹), firma de Dolphin, instrucciones dcbf sc |
| 3 | `DCStoreRange` | 80200660 | C | firma de Dolphin, instrucciones dcbst sc |
| 3 | `DCFlushRangeNoSync` | 80200690 | C | firma de Dolphin, instrucciones dcbf sin sc (80200660 descartada: instrucciones dcbst sc, se esperaba dcbf sin sc) |
| 3 | `ICInvalidateRange` | 802006BC | C | orden (bloque OSGetArenaHi…__OSCacheInit ¹), firma de Dolphin, instrucciones icbi |
| 3 | `ICFlashInvalidate` | 802006F0 | C | orden (bloque OSGetArenaHi…__OSCacheInit), registros SPR1008 |
| 3 | `ICEnable` | 80200700 | C | orden (bloque OSGetArenaHi…__OSCacheInit), registros SPR1008 |
| 3 | `LCDisable` | 80200714 | C | orden (bloque OSGetArenaHi…__OSCacheInit), firma de Dolphin, registros SPR920 |
| 3 | `EXIInit` | 80208740 | C | firma de Dolphin, registros CC006800 CC00680C CC006814 CC006820 … |
| 3 | `EXILock` | 80208914 | C | orden (bloque SetExiInterruptMask…EXIGetID), firma de Dolphin |
| 3 | `EXIUnlock` | 80208A08 | C | orden (bloque SetExiInterruptMask…EXIGetID), firma de Dolphin |
| 3 | `EXISelect` | 80208154 | C | orden (align.py), firma de Dolphin |
| 3 | `EXIDeselect` | 80208280 | C | orden (bloque SetExiInterruptMask…EXIGetID), firma de Dolphin |
| 3 | `EXIGetID` | 80208B24 | C | orden (bloque SetExiInterruptMask…EXIGetID ¹), firma de Dolphin |
| 3 | `EXIImm` | 802075EC | C | orden (align.py), firma de Dolphin |
| 3 | `EXIImmEx` | 80207848 | C | orden (align.py), firma de Dolphin |
| 3 | `EXIDma` | 802078E8 | C | orden (align.py), firma de Dolphin |
| 3 | `EXISync` | 802079D4 | C | orden (align.py ¹), firma de Dolphin |
| 3 | `EXIProbe` | 80207E58 | C | orden (align.py), firma de Dolphin |
| 3 | `EXIProbeEx` | 80207ED8 | C | orden (align.py), firma de Dolphin |
| 3 | `EXIAttach` | 80207F8C | C | orden (align.py), firma de Dolphin |
| 3 | `EXIDetach` | 80208098 | C | orden (align.py), firma de Dolphin |
| 3 | `EXISetExiCallback` | 80207C68 | C | orden (align.py), firma de Dolphin |
| 3 | `EXIClearInterrupts` | 80207C20 | C | orden (align.py), firma de Dolphin |
| 3 | `EXIGetState` | 80208AE4 | 1 | orden (bloque SetExiInterruptMask…EXIGetID) |
| 3 | `SIInit` | 80209D9C | C | orden (align.py ¹), firma de Dolphin, registros CC006400 CC006434 |
| 3 | `SIGetType` | 8020A898 | C | orden (bloque SIBusy…SIRefreshSamplingRate), firma de Dolphin |
| 3 | `SIGetTypeAsync` | 8020AA5C | C | orden (bloque SIBusy…SIRefreshSamplingRate), firma de Dolphin |
| 3 | `SITransfer` | 8020A494 | C | orden (bloque SIBusy…SIRefreshSamplingRate), firma de Dolphin |
| 3 | `__SITransfer` | 80209E50 | C | orden (align.py), firma de Dolphin, registros CC006400 CC006420 CC006434 CC006438 … |
| 3 | `SIGetStatus` | 8020A05C | C | orden (align.py), firma de Dolphin, registros CC006438 |
| 3 | `SISetCommand` | 8020A0D8 | C | orden (align.py), traza: 1 llamadas con canal 0-3 y orden 0x400300 (0x40 = CMD_DIRECT del mando de GameCube en Dolphin) |
| 3 | `SITransferCommands` | 8020A0EC | C | orden (align.py), registros CC006438 |
| 3 | `SISetXY` | 8020A0FC | C | orden (align.py ¹), firma de Dolphin, registros CC006430 |
| 3 | `SIEnablePolling` | 8020A168 | C | orden (align.py), firma de Dolphin, registros CC006430 CC006438 |
| 3 | `SIDisablePolling` | 8020A204 | C | orden (align.py), firma de Dolphin, registros CC006430 |
| 3 | `SIGetResponse` | 8020A344 | C | orden (bloque SIBusy…SIRefreshSamplingRate), firma de Dolphin |
| 3 | `SIGetResponseRaw` | 8020A270 | C | orden (align.py), firma de Dolphin, registros CC006438 |
| 3 | `SIRegisterPollingHandler` | 80209BDC | C | orden (align.py), firma de Dolphin |
| 3 | `SIUnregisterPollingHandler` | 80209CA8 | C | orden (align.py), firma de Dolphin |
| 3 | `SIEnablePollingInterrupt` | 80209B44 | C | orden (align.py), firma de Dolphin, registros CC006434 |
| 3 | `SIBusy` | 802094A8 | C | orden (bloque SIBusy…SIRefreshSamplingRate), firma de Dolphin |
| 3 | `SIIsChanBusy` | 802094C8 | C | orden (bloque SIBusy…SIRefreshSamplingRate), firma de Dolphin |
| 3 | `SISetSamplingRate` | 8020AD08 | 1 | firma de Dolphin |
| 3 | `SIRefreshSamplingRate` | 8020ADEC | C | orden (bloque SIBusy…SIRefreshSamplingRate), firma de Dolphin |
| 4 | `OSGetTime` | 80207040 | C | orden (bloque OSGetTime…__OSGetSystemTime), registros SPR268 SPR269 |
| 4 | `OSGetTick` | 80207058 | C | orden (bloque OSGetTime…__OSGetSystemTime), registros SPR268 |
| 4 | `__OSGetSystemTime` | 80207060 | C | orden (bloque OSGetTime…__OSGetSystemTime), firma de Dolphin |
| 4 | `OSInitAlarm` | 801FF5DC | C | orden (bloque OSInit…DLInsert), instala el manejador de la excepción 8 |
| 4 | `OSCreateAlarm` | 801FF628 | C | orden (bloque OSInit…DLInsert ¹), traza: 199 llamadas dejan handler y tag a 0; 197 de esas alarmas llegan después a OSSetAlarm |
| 4 | `OSSetAlarm` | 801FF888 | C | orden (bloque OSInit…DLInsert), firma de Dolphin |
| 4 | `OSCancelAlarm` | 801FF8F0 | C | orden (bloque OSInit…DLInsert), firma de Dolphin |
| 4 | `OSSaveContext` | 80200CE4 | C | orden (align.py), firma de Dolphin |
| 4 | `OSLoadContext` | 80200D64 | C | orden (align.py), escribe SRR0 y SRR1 y termina en rfi, con GPR, CR, LR, CTR, XER, SRR0 y SRR1 cargados de r3 en las posiciones de OSContext |
| 5 | `DVDInit` | 8020D798 | C | firma de Dolphin, traza: primera llamada (desde 801FF120) antes de toda DVDOpen, lectura o consulta de estado, registros CC006000 CC006004 (8020D4FC descartada: su traza la identifica como DVDReadAsyncPrio; 8020D5EC descartada: su cadena la identifica como DVDReadPrio) |
| 5 | `DVDOpen` | 8020D1EC | C | cadena "Warning: DVDOpen(): file", traza: 94 llamadas; cada ruta es un fichero de la FST, devuelve TRUE y DVDFileInfo.length (0x34) = tamaño del fichero; startAddr (0x30) fijo por fichero |
| 5 | `DVDClose` | 8020D2B4 | C | orden (align.py), firma de Dolphin |
| 5 | `DVDConvertPathToEntrynum` | 8020CEF8 | C | orden (align.py), firma de Dolphin |
| 5 | `DVDReadPrio` | 8020D5EC | 1 | cadena "DVDRead(): specified area is out of the file" |
| 5 | `DVDReadAsyncPrio` | 8020D4FC | C | orden (bloque __DVDFSInit…DVDInit), cadena "DVDReadAsync(): specified area is out of the file", firma de Dolphin, traza: 187 lecturas; devuelve TRUE, el 5.º argumento es código y el búfer acaba con los bytes de ese fichero de la ISO desde offset (187 llegan después de volver) (8020D438 descartada: solo orden; 8020D4FC tiene cadena o traza y otra prueba) |
| 5 | `DVDReadAbsAsyncPrio` | 8020F380 | C | orden (align.py), firma de Dolphin |
| 5 | `DVDGetCommandBlockStatus` | 8020F7D0 | C | firma de Dolphin, traza: 400 llamadas sobre el DVDFileInfo de una lectura asíncrona; devuelve su campo state (0x0C): 55×0, 345×1 |
| 5 | `DVDGetDriveStatus` | 8020F81C | C | orden (align.py), firma de Dolphin |
| 5 | `DVDCancel` | 8020FBA4 | C | orden (align.py ¹), firma de Dolphin |
| 5 | `DVDCancelAsync` | 8020F928 | C | orden (align.py ¹), firma de Dolphin |
| 5 | `DVDReadDiskID` | 8020F52C | C | orden (align.py), firma de Dolphin |
| 5 | `DVDGetCurrentDiskID` | 8020FC74 | 1 | orden (align.py) |
| 5 | `DVDCheckDisk` | 8020FC7C | C | orden (align.py ¹), firma de Dolphin, registros CC006004 |
| 5 | `DVDInquiryAsync` | 8020F6BC | C | firma de Dolphin, traza: 1 llamada (desde 801FF15C); devuelve TRUE y deja el bloque con la orden 14 (DVD_COMMAND_INQUIRY), 32 bytes, addr = info y el callback recibido |
| 5 | `DVDSetAutoInvalidation` | 8020F8C8 | 1 | orden (align.py) |
| 5 | `DVDResume` | 8020F8D8 | 1 | firma de Dolphin |
| 5 | `DVDReset` | 8020F78C | C | orden (align.py), firma de Dolphin, registros CC006000 CC006004 |
| 6 | `VIInit` | 80210C20 | C | orden (bloque __VIRetraceHandler…VIGetDTVStatus ¹), firma de Dolphin, registros CC002000 CC002002 CC002030 CC002034 … |
| 6 | `VIConfigure` | 80211598 | C | orden (bloque __VIRetraceHandler…VIGetDTVStatus ¹), firma de Dolphin |
| 6 | `VIFlush` | 80212154 | C | orden (bloque __VIRetraceHandler…VIGetDTVStatus ¹), firma de Dolphin |
| 6 | `VISetNextFrameBuffer` | 80212284 | C | orden (bloque __VIRetraceHandler…VIGetDTVStatus), firma de Dolphin |
| 6 | `VISetBlack` | 802122F0 | C | orden (bloque __VIRetraceHandler…VIGetDTVStatus), firma de Dolphin |
| 6 | `VIGetRetraceCount` | 8021236C | 1 | orden (bloque __VIRetraceHandler…VIGetDTVStatus) |
| 6 | `VIGetNextField` | 80212418 | 1 | orden (bloque __VIRetraceHandler…VIGetDTVStatus ¹) |
| 6 | `VIGetCurrentLine` | 802124B4 | C | orden (bloque __VIRetraceHandler…VIGetDTVStatus), firma de Dolphin, registros CC002000 CC00202C CC00202E |
| 6 | `VISetPreRetraceCallback` | 802108F8 | C | orden (bloque __VIRetraceHandler…VIGetDTVStatus), traza: 1 llamada; devuelve el callback anterior y el que registra (80254320) se ejecuta 59.45 veces por segundo (retrazado), desde 802107AC |
| 6 | `VISetPostRetraceCallback` | 8021093C | 1 | orden (bloque __VIRetraceHandler…VIGetDTVStatus) |
| 6 | `VIGetTvFormat` | 8021254C | C | orden (bloque __VIRetraceHandler…VIGetDTVStatus ¹), firma de Dolphin |
| 6 | `VIGetDTVStatus` | 802125B4 | C | orden (bloque __VIRetraceHandler…VIGetDTVStatus), firma de Dolphin, registros CC00206E |
| 6 | `VIWaitForRetrace` | 802110D0 | C | orden (align.py), firma de Dolphin |
| 7 | `GXInit` | 80224094 | C | orden (bloque __GXDefaultTexRegionCallback…__GXWriteFifoIntReset ¹), registros CC000006 |
| 7 | `GXSetCPUFifo` | 80225378 | C | orden (bloque __GXDefaultTexRegionCallback…__GXWriteFifoIntReset ¹), firma de Dolphin, registros CC00300C CC003010 CC003014 |
| 7 | `GXSetGPFifo` | 802254A0 | C | orden (bloque __GXDefaultTexRegionCallback…__GXWriteFifoIntReset), firma de Dolphin, registros CC000020 CC000022 CC000024 CC000026 … |
| 7 | `__GXFifoInit` | 8022565C | C | orden (bloque __GXDefaultTexRegionCallback…__GXWriteFifoIntReset), firma de Dolphin |
| 7 | `__GXPEInit` | 80227518 | C | orden (bloque GXSetDrawDone…__GXPEInit ¹), firma de Dolphin, registros CC00100A |
| 7 | `__GXAbort` | 80226E98 | C | firma de Dolphin, registros CC003000 CC003018 CC00404E CC004050 |
| 7 | `GXFlush` | 80226E3C | 1 | firma de Dolphin |
| 7 | `GXDrawDone` | 802271C0 | C | firma de Dolphin, traza: 400 llamadas; en cada una se ejecuta una vez el callback de fin de dibujo registrado con GXSetDrawDoneCallback (8025479C): vuelve tras el fin de dibujo |
| 7 | `GXWaitDrawDone` | 80227174 | C | orden (bloque GXSetDrawDone…__GXPEInit), firma de Dolphin |
| 7 | `GXSetDrawDoneCallback` | 80227454 | C | orden (bloque GXSetDrawDone…__GXPEInit), traza: 1 llamada; devuelve el callback anterior y el que registra (8025479C) se ejecuta una vez dentro de cada GXDrawDone (400 de 400, desde 802274EC) |
| 7 | `GXSetDrawSyncCallback` | — | N |  |
| 7 | `GXPokeAlphaMode` | 80227264 | C | orden (bloque GXSetDrawDone…__GXPEInit), registros CC001006 |
| 7 | `GXPokeAlphaRead` | 80227278 | C | firma de Dolphin, registros CC001008 |
| 7 | `GXPokeAlphaUpdate` | 80227298 | C | orden (bloque GXSetDrawDone…__GXPEInit ¹), registros CC001002 |
| 7 | `GXPokeBlendMode` | 802272B0 | C | firma de Dolphin, registros CC001002 |
| 7 | `GXPokeColorUpdate` | 80227314 | C | orden (bloque GXSetDrawDone…__GXPEInit ¹), registros CC001002 |
| 7 | `GXPokeDstAlpha` | 8022732C | C | firma de Dolphin, registros CC001004 (80227350 descartada: escribe CC001002, no CC001004) |
| 7 | `GXPokeDither` | 80227350 | C | orden (bloque GXPokeDstAlpha…GXPokeZMode ¹), registros CC001002 (80227368 descartada: escribe CC001000, no CC001002) |
| 7 | `GXPokeZMode` | 80227368 | C | orden (bloque GXPokeDstAlpha…GXPokeZMode ¹), firma de Dolphin, registros CC001000 |
| 7 | `GXSetGPMetric` | 8022C2A0 | C | orden (bloque GXSetScissorBoxOffset…GXClearGPMetric ¹), firma de Dolphin |
| 7 | `GXClearGPMetric` | 8022CAE8 | C | orden (bloque GXSetScissorBoxOffset…GXClearGPMetric), registros CC000004 |
| 8 | `AIInit` | 802149EC | C | orden (bloque AIRegisterDMACallback…__AI_SRC_INIT ¹), firma de Dolphin, registros CC006C00 CC006C04 CC006C0C |
| 8 | `AIInitDMA` | 80214634 | C | orden (align.py), firma de Dolphin, registros CC005030 CC005032 CC005036 |
| 8 | `AIStartDMA` | 802146BC | C | orden (align.py), registros CC005036 |
| 8 | `AIRegisterDMACallback` | 802145F0 | 1 | orden (align.py) |
| 8 | `AISetDSPSampleRate` | 802147BC | C | orden (align.py), firma de Dolphin, registros CC006C00 |
| 8 | `AIGetDSPSampleRate` | 8021489C | C | orden (align.py), registros CC006C00 |
| 8 | `AISetStreamPlayState` | 802146D4 | C | orden (align.py), firma de Dolphin, registros CC006C00 |
| 8 | `AIGetStreamPlayState` | 802147AC | C | orden (align.py), registros CC006C00 |
| 8 | `AISetStreamVolLeft` | 80214994 | C | orden (align.py), registros CC006C04 |
| 8 | `AISetStreamVolRight` | 802149C0 | C | orden (align.py), registros CC006C04 |
| 8 | `AIGetStreamVolLeft` | 802149B0 | C | orden (align.py), registros CC006C04 |
| 8 | `AIGetStreamVolRight` | 802149DC | C | orden (align.py), registros CC006C04 |
| 8 | `AIGetStreamSampleRate` | 80214984 | C | orden (align.py), registros CC006C00 |
| 8 | `DSPInit` | 8021C678 | C | orden (bloque DSPCheckMailToDSP…__DSP_remove_task ¹), firma de Dolphin, registros CC00500A |
| 8 | `DSPAddTask` | 8021C744 | C | orden (bloque DSPCheckMailToDSP…__DSP_remove_task), firma de Dolphin |
| 8 | `DSPCheckMailToDSP` | 8021C62C | C | orden (bloque DSPCheckMailToDSP…__DSP_remove_task), registros CC005000 |
| 8 | `DSPCheckMailFromDSP` | 8021C63C | C | orden (bloque DSPCheckMailToDSP…__DSP_remove_task), registros CC005004 |
| 8 | `DSPSendMailToDSP` | 8021C664 | C | orden (bloque DSPCheckMailToDSP…__DSP_remove_task), registros CC005000 CC005002 |
| 8 | `DSPReadMailFromDSP` | 8021C64C | C | orden (bloque DSPCheckMailToDSP…__DSP_remove_task), registros CC005004 CC005006 |
| 8 | `DSPCheckInit` | 8021C73C | 1 | orden (bloque DSPCheckMailToDSP…__DSP_remove_task) |
| 8 | `DSPAssertTask` | 8021C7B4 | C | orden (bloque DSPCheckMailToDSP…__DSP_remove_task), registros CC00500A |
| 8 | `AXInit` | — | N | (80216D98: traza sin otra prueba, no cuenta) |
| 8 | `AXInitEx` | — | N |  |
| 8 | `AXRegisterCallback` | 80218548 | C | orden (align.py), traza: 1 llamada con 800EF390, que después se ejecuta 200.1 veces por segundo de juego desde 80217E80 (__AXOutNewFrame) |
| 8 | `__AXOutInit` | 802181A8 | C | orden (align.py ¹), traza: registra el callback de AI 80217F90 (desde 802184A4), prepara el DMA con 640 bytes (desde 8021852C), en ese orden y una sola vez |
| 8 | `__AXOutInitDSP` | 802180DC | C | orden (align.py ¹), traza: su única DSPAddTask (desde 80218184) carga el microcódigo de 803A76C0 (0x1EC0 bytes), HashEctor E2136399: AX en UCodes.cpp de Dolphin |
| 8 | `__AXOutNewFrame` | 80217DD8 | C | orden (bloque AXInit…AXRegisterCallback ¹), traza: 200 veces, dos correos al DSP: BABE0180 (lista de órdenes de AX) y su dirección (803DAB00, 803DAE00), 200.1 veces por segundo de juego |
| 8 | `ARInit` | 802150CC | C | orden (bloque ARRegisterDMACallback…ARQPostRequest ¹), firma de Dolphin, registros CC00501A |
| 8 | `ARAlloc` | 80214FF0 | C | orden (align.py), firma de Dolphin |
| 8 | `ARFree` | 80215058 | C | orden (align.py), firma de Dolphin |
| 8 | `ARStartDMA` | 80214F00 | C | orden (align.py), firma de Dolphin, registros CC005020 CC005022 CC005024 CC005026 … |
| 8 | `ARRegisterDMACallback` | 80214EBC | 1 | orden (align.py) |
| 8 | `ARGetSize` | — | N |  |
| 8 | `ARQInit` | 80216BCC | C | orden (bloque ARRegisterDMACallback…ARQPostRequest ¹), firma de Dolphin |
| 8 | `ARQPostRequest` | 80216C3C | C | orden (bloque ARRegisterDMACallback…ARQPostRequest), firma de Dolphin |
| 3 | `__OSReadROM` | 8020562C | C | traza: 48 llamadas desde 80202B08; trozos de hasta 256 bytes seguidos de 1FCF00 a 1FFEFF (fuente ANSI de la ROM del IPL) y todas devuelven TRUE, lee la ROM del IPL: EXILock y EXISelect (0, 1), EXIImm de 4 bytes con desplazamiento << 6 y EXIDma de r4 bytes en r3 |
| 6 | `PADRead` | 8021379C | C | orden (bloque PADClamp…PADSetSamplingCallback), traza: 400 llamadas desde 8010D4CC; deja un PADStatus por canal con su error de PAD y devuelve la máscara de canales con motor; en 399, mando en el puerto 0 (err 0, máscara 80000000) y ninguno en los demás (err -1) |
| 9 | `CARDProbeEx` | 80220F58 | C | orden (align.py ¹), firma de Dolphin |
| 9 | `CARDMountAsync` | 8022161C | C | orden (align.py), firma de Dolphin |
| 9 | `CARDUnmount` | 80221858 | C | orden (bloque __CARDExtHandler…CARDSetStatusAsync), firma de Dolphin |
| 9 | `DoUnmount` | 802217BC | C | orden (align.py), firma de Dolphin |
| 9 | `__CARDReadSegment` | 8021DC60 | C | orden (align.py), firma de Dolphin |
| 9 | `__CARDWritePage` | 8021DD94 | C | orden (align.py), firma de Dolphin |
| 9 | `__CARDEraseSector` | 8021DEB0 | C | orden (align.py), firma de Dolphin |
| 3 | `UnlockSram` | 80205298 | C | orden (align.py ¹), firma de Dolphin |

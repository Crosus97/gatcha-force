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
  `GG4E08-bloques.txt`. Cadenas: `GG4E08-cadenas.txt`.

**Estados:** C = dos pruebas distintas en la misma dirección y ninguna en otra; 1 = una prueba;
N = ninguna; X = conflicto (pruebas en direcciones distintas, o la misma dirección con pruebas
para otro nombre).

**Resultado: 156 funciones. C 115, 1 29, N 4, X 8.** (`OSGetResetCode` se añadió en el paso 3,
cuando el arranque llegó a ella: `ClearArena`, en `OSInit`, la llama en 801FEC50.)

## Conflictos (X), con lo que dicen las pruebas

Se resuelven **antes del paso 5** con una prueba dinámica: el juego en ModernGekko (solo como
referencia) registra qué direcciones se llaman, y con qué argumentos, al leer ficheros y al
iniciar la caché y GX. Las cuatro sin localizar, antes del paso en que hagan falta.

| Función | Qué choca | Lectura (pendiente de confirmar) |
|---|---|---|
| `DVDInit` | `align.py` la pone en 8020D4FC y el bloque `__DVDFSInit…DVDInit` en 8020D5EC, ambos con tamaño ¹; firma y registros DI, en 8020D798 | Las dos pruebas de orden fallan porque a Melee le faltan `DVDOpen` y `DVDReadPrio` en ese bloque. 8020D4FC y 8020D5EC tienen cadenas de `DVDReadAsync()` y `DVDRead()`. Lo coherente es 8020D798 |
| `DVDReadAsyncPrio` | `align.py`: 8020D438 (¹); orden de bloque, cadena y firma: 8020D4FC | 8020D4FC (tres pruebas); el emparejamiento de `align.py` es la errata del apéndice A |
| `DVDReadPrio` | Cadena en 8020D5EC, la misma dirección que una prueba de orden falsa de `DVDInit` | Se resuelve con `DVDInit`; aun así solo tiene una prueba (Melee no tiene `DVDReadPrio`) |
| `DCStoreRange`, `DCFlushRangeNoSync` | Firma: 80200660 = `DCStoreRange`, 80200690 = `DCFlushRangeNoSync`; el bloque empareja `DCFlushRangeNoSync` con 80200660 por tamaño idéntico | Al SDK de Gotcha Force le falta una función de la serie (`DCZeroRange`) y todas miden 4 bytes menos; la firma es la lectura coherente |
| `GXPokeDstAlpha`, `GXPokeDither`, `GXPokeZMode` | Firma: 8022732C = `GXPokeDstAlpha`, 80227368 = `GXPokeZMode`; el bloque corre una posición `GXPokeDstAlpha` y `GXPokeDither` | Con la firma: `GXPokeDither` = 80227350 (entre las dos), que tocaría `0xCC001002`. Pendiente |

## Sin localizar (N)

- `AXInit`, `AXInitEx`: candidatas 80216D98 (36 bytes, llama a 80216DBC) y 80216DBC (76 bytes,
  llama a `OSRegisterVersion` y a `__AXAllocInit`, `__AXVPBInit`, `__AXSPBInit`, `__AXAuxInit`…),
  justo antes de `__AXAllocInit`. Sin firma, cadena ni registros: hace falta otra prueba.
- `GXSetDrawSyncCallback`: candidata 80227388 (68 bytes, entre `GXPokeZMode` y
  `GXTokenInterruptHandler`). Melee no la tiene y su firma de 68 bytes sale en siete sitios.
- `ARGetSize`: no aparece. En Melee va entre `ARInit` y `__ARHandler`, y en Gotcha Force esas
  dos son contiguas (802150CC + 196 = 80215190): probablemente no está en el DOL.

## Tabla

|---|---|---|---|---|
| 3 | `OSReport` | 802013F4 | C | orden (bloque OSReport…OSSetErrorHandler), firma de Dolphin |
| 3 | `OSPanic` | 80201474 | C | orden (bloque OSReport…OSSetErrorHandler), firma de Dolphin |
| 3 | `__OSInitAudioSystem` | 8020035C | C | orden (align.py), firma de Dolphin, registros CC005000 CC005004 CC005006 CC00500A |
| 3 | `__OSStopAudioSystem` | 80200518 | C | orden (align.py), firma de Dolphin, registros CC005000 CC005004 CC005006 CC00500A |
| 3 | `__OSInterruptInit` | 80203830 | C | orden (align.py), firma de Dolphin, registros CC003004 |
| 3 | `__OSSetInterruptHandler` | 80203800 | 1 | orden (align.py) |
| 3 | `__OSGetInterruptHandler` | 8020381C | 1 | orden (align.py) |
| 3 | `__OSMaskInterrupts` | 80203B7C | C | orden (align.py), firma de Dolphin |
| 3 | `__OSUnmaskInterrupts` | 80203C04 | C | orden (bloque OSDisableInterrupts…__OSDispatchInterrupt), firma de Dolphin |
| 3 | `__OSGetDIConfig` | 801FF59C | C | orden (bloque OSInit…DLInsert), registros CC006024 |
| 3 | `__OSInitMemoryProtection` | 80204204 | C | orden (align.py ¹), firma de Dolphin, registros CC004010 CC004020 CC004028 |
| 3 | `__OSInitSram` | 802050A4 | C | orden (align.py ¹), firma de Dolphin |
| 3 | `__OSLockSram` | 802051E0 | C | orden (align.py), firma de Dolphin |
| 3 | `__OSLockSramEx` | 8020523C | C | orden (align.py), firma de Dolphin |
| 3 | `__OSUnlockSram` | 802055D4 | 1 | orden (align.py) |
| 3 | `__OSUnlockSramEx` | 802055F8 | 1 | orden (align.py) |
| 3 | `__OSSyncSram` | 8020561C | 1 | orden (align.py) |
| 3 | `OSGetResetButtonState` | 80204C94 | C | orden (align.py ¹), firma de Dolphin, registros CC003000 |
| 3 | `OSGetResetCode` | 80204B70 | C | orden (bloque OSRegisterResetFunction…OSGetResetButtonState), registros CC003024 |
| 3 | `OSGetFontEncode` | 80202A60 | 1 | firma de Dolphin |
| 3 | `DCEnable` | 802005F0 | C | orden (align.py), registros SPR1008 |
| 3 | `DCInvalidateRange` | 80200604 | C | orden (bloque OSGetArenaHi…__OSCacheInit ¹), firma de Dolphin |
| 3 | `DCFlushRange` | 80200630 | C | orden (bloque OSGetArenaHi…__OSCacheInit ¹), firma de Dolphin |
| 3 | `DCStoreRange` | 80200660 | X | 80200660: firma de Dolphin; misma dirección que DCFlushRangeNoSync |
| 3 | `DCFlushRangeNoSync` | 80200660 / 80200690 | X | 80200660: orden (bloque OSGetArenaHi…__OSCacheInit); 80200690: firma de Dolphin; misma dirección que DCStoreRange |
| 3 | `ICInvalidateRange` | 802006BC | C | orden (bloque OSGetArenaHi…__OSCacheInit ¹), firma de Dolphin |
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
| 3 | `SISetCommand` | 8020A0D8 | 1 | orden (align.py) |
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
| 4 | `OSInitAlarm` | 801FF5DC | 1 | orden (bloque OSInit…DLInsert) |
| 4 | `OSCreateAlarm` | 801FF628 | 1 | orden (bloque OSInit…DLInsert ¹) |
| 4 | `OSSetAlarm` | 801FF888 | C | orden (bloque OSInit…DLInsert), firma de Dolphin |
| 4 | `OSCancelAlarm` | 801FF8F0 | C | orden (bloque OSInit…DLInsert), firma de Dolphin |
| 5 | `DVDInit` | 8020D4FC / 8020D5EC / 8020D798 | X | 8020D4FC: orden (align.py ¹); 8020D5EC: orden (bloque __DVDFSInit…DVDInit ¹); 8020D798: firma de Dolphin, registros CC006000 CC006004; misma dirección que DVDReadAsyncPrio, DVDReadPrio |
| 5 | `DVDOpen` | 8020D1EC | 1 | cadena "Warning: DVDOpen(): file" |
| 5 | `DVDClose` | 8020D2B4 | C | orden (align.py), firma de Dolphin |
| 5 | `DVDConvertPathToEntrynum` | 8020CEF8 | C | orden (align.py), firma de Dolphin |
| 5 | `DVDReadPrio` | 8020D5EC | X | 8020D5EC: cadena "DVDRead(): specified area is out of the file"; misma dirección que DVDInit |
| 5 | `DVDReadAsyncPrio` | 8020D438 / 8020D4FC | X | 8020D438: orden (align.py ¹); 8020D4FC: orden (bloque __DVDFSInit…DVDInit), cadena "DVDReadAsync(): specified area is out of the file", firma de Dolphin; misma dirección que DVDInit |
| 5 | `DVDReadAbsAsyncPrio` | 8020F380 | C | orden (align.py), firma de Dolphin |
| 5 | `DVDGetCommandBlockStatus` | 8020F7D0 | 1 | firma de Dolphin |
| 5 | `DVDGetDriveStatus` | 8020F81C | C | orden (align.py), firma de Dolphin |
| 5 | `DVDCancel` | 8020FBA4 | C | orden (align.py ¹), firma de Dolphin |
| 5 | `DVDCancelAsync` | 8020F928 | C | orden (align.py ¹), firma de Dolphin |
| 5 | `DVDReadDiskID` | 8020F52C | C | orden (align.py), firma de Dolphin |
| 5 | `DVDGetCurrentDiskID` | 8020FC74 | 1 | orden (align.py) |
| 5 | `DVDCheckDisk` | 8020FC7C | C | orden (align.py ¹), firma de Dolphin, registros CC006004 |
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
| 6 | `VISetPreRetraceCallback` | 802108F8 | 1 | orden (bloque __VIRetraceHandler…VIGetDTVStatus) |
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
| 7 | `GXDrawDone` | 802271C0 | 1 | firma de Dolphin |
| 7 | `GXWaitDrawDone` | 80227174 | C | orden (bloque GXSetDrawDone…__GXPEInit), firma de Dolphin |
| 7 | `GXSetDrawDoneCallback` | 80227454 | 1 | orden (bloque GXSetDrawDone…__GXPEInit) |
| 7 | `GXSetDrawSyncCallback` | — | N |  |
| 7 | `GXPokeAlphaMode` | 80227264 | C | orden (bloque GXSetDrawDone…__GXPEInit), registros CC001006 |
| 7 | `GXPokeAlphaRead` | 80227278 | C | firma de Dolphin, registros CC001008 |
| 7 | `GXPokeAlphaUpdate` | 80227298 | C | orden (bloque GXSetDrawDone…__GXPEInit ¹), registros CC001002 |
| 7 | `GXPokeBlendMode` | 802272B0 | C | firma de Dolphin, registros CC001002 |
| 7 | `GXPokeColorUpdate` | 80227314 | C | orden (bloque GXSetDrawDone…__GXPEInit ¹), registros CC001002 |
| 7 | `GXPokeDstAlpha` | 8022732C / 80227350 | X | 8022732C: firma de Dolphin, registros CC001004; 80227350: orden (bloque GXSetDrawDone…__GXPEInit ¹), registros CC001002 |
| 7 | `GXPokeDither` | 80227368 | X | 80227368: orden (bloque GXSetDrawDone…__GXPEInit ¹), registros CC001000; misma dirección que GXPokeZMode |
| 7 | `GXPokeZMode` | 80227368 | X | 80227368: firma de Dolphin, registros CC001000; misma dirección que GXPokeDither |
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
| 8 | `AXInit` | — | N |  |
| 8 | `AXInitEx` | — | N |  |
| 8 | `AXRegisterCallback` | 80218548 | 1 | orden (align.py) |
| 8 | `__AXOutInit` | 802181A8 | 1 | orden (align.py ¹) |
| 8 | `__AXOutInitDSP` | 802180DC | 1 | orden (align.py ¹) |
| 8 | `ARInit` | 802150CC | C | orden (bloque ARRegisterDMACallback…ARQPostRequest ¹), firma de Dolphin, registros CC00501A |
| 8 | `ARAlloc` | 80214FF0 | C | orden (align.py), firma de Dolphin |
| 8 | `ARFree` | 80215058 | C | orden (align.py), firma de Dolphin |
| 8 | `ARStartDMA` | 80214F00 | C | orden (align.py), firma de Dolphin, registros CC005020 CC005022 CC005024 CC005026 … |
| 8 | `ARRegisterDMACallback` | 80214EBC | 1 | orden (align.py) |
| 8 | `ARGetSize` | — | N |  |
| 8 | `ARQInit` | 80216BCC | C | orden (bloque ARRegisterDMACallback…ARQPostRequest ¹), firma de Dolphin |
| 8 | `ARQPostRequest` | 80216C3C | C | orden (bloque ARRegisterDMACallback…ARQPostRequest), firma de Dolphin |

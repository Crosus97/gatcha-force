# Roadmap

Estado: [x] hecho, [ ] pendiente.

## Fase 0: análisis

- [x] Verificar el dump y extraer el disco.
- [x] Identificar SDK, middleware y motor.
- [x] Recompilar `main.dol` con DolRecomp y compilar el C generado.

## Fase 1: primer arranque

- [x] `make check` y `make tools` en la máquina de desarrollo (WSL2, Ubuntu 24.04).
- [x] `make recompile` y `make run` con el backend C; anotado hasta dónde llega
      (`docs/ANALISIS.md`, "Primer arranque").
- [ ] `--headless` se cae en ImGui si no se pasa `--graphics Null`. Decidir si se
      documenta como parche para upstream.
- [ ] Averiguar qué lee el juego en el hueco 0x003D9960-0x26B49800 del disco, fuera del FST,
      y si ModernGekko lo sirve bien arrancando desde `extracted/`.
- [x] Con ventana llega a la pantalla de título (logos bien renderizados, 4:3).
- [x] Averiguar por qué baja de 30 a unos 10 FPS: en WSL el único dispositivo Vulkan es
      llvmpipe (CPU); con Null la CPU emulada va unas 3 veces más rápido.
- [ ] Medir el rendimiento con GPU real: `--graphics OGL` en WSL, Linux nativo o Windows.
- [ ] Revisar los avisos de código automodificable (`docs/ANALISIS.md`).
      Decidir cuáles necesitan parche.

## Fase 2: entender el código

- [ ] Mapa de símbolos: firmas del Dolphin SDK y de HSD (decompilación de Melee).
      DolRecomp acepta un fichero MAP para nombrar funciones en la salida.
- [ ] Documentar el formato de los contenedores AFS y de los ficheros que contienen.
      Referencia: proyecto NeoGF de Virtual World RE.

## Fase 3: Steam Deck

- [ ] `GCPadNew.ini` con el mando de la Steam Deck.
      ModernGekko lo lee de `~/.local/share/moderngekko/Config/` y no lo crea por sí solo.
- [ ] Build Linux x86_64 que arranque en el modo escritorio de la Deck.
- [ ] Lanzarlo desde el modo juego como juego no-Steam.
- [ ] Decidir cómo empaquetar las dependencias (formato por decidir).

## Fase 4: Windows

- [ ] Build con MSVC (Visual Studio 2022), que es la vía que documenta la plantilla.

## Fase 5: mejoras

- [ ] Resolución interna alta: la escala el renderizador de Dolphin, sin FSR ni reescalado.
- [ ] Panorámico real: 16:10 en la pantalla de la Deck, 16:9 en TV y monitor.
      Ajustar el aspecto de la cámara (HSD CObj) y recolocar el HUD en vez de estirarlo.
      Comprobar antes si el juego trae alguna opción de 16:9 propia.
- [ ] Framerate. Requiere entender primero el código de cámara y render.

## Pendiente de decidir

- [ ] Licencia del repositorio. Si se distribuyen binarios, GPL-3.0 por ModernGekko.

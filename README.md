# Gatcha Force

Port nativo no oficial de *Gotcha Force* (Capcom, GameCube, 2003) a PC mediante recompilación estática.

- Objetivo principal: Linux x86_64, para jugarlo en Steam Deck.
- Objetivo secundario: Windows x64.

El repositorio no contiene ningún dato del juego. Hace falta un dump propio del disco
(`GG4E08`, versión USA, revisión 0).

Ese ISO es lo único que necesita el proyecto. Todo, incluidas las mejoras (panorámico,
interfaz, ajustes), se construye en tu máquina a partir de él: no hace falta BIOS de GameCube,
ni ficheros de otros juegos, ni packs de texturas o audio de terceros.

## Cómo funciona

El objetivo es un port nativo, no recompilación más emulación:

1. [DolRecomp](https://github.com/ExpansionPak/DolRecomp) traduce el código PowerPC de `main.dol` a C.
   El resultado es un módulo nativo que se ejecuta sin emulación de CPU.
2. Las funciones del SDK de GameCube que hablan con el hardware (OS, DVD, PAD/SI, CARD,
   AI/DSP/AX, VI…) se sustituyen por versiones nativas.
3. Un renderizador propio traduce las órdenes GX del juego a Vulkan o D3D12, y un mezclador
   nativo sustituye al DSP.
4. No se emula el hardware de la consola: ni GPU, ni DSP, ni reloj de ciclos (CoreTiming).

El diseño está en `docs/RUNTIME-NATIVO.md`. Está en desarrollo, en `runtime/`.

Para montar el entorno de desarrollo en otra máquina: `docs/ENTORNO.md`.

**Estado actual (0.0.4).** El módulo corre sobre
[ModernGekko](https://github.com/ExpansionPak/ModernGekko), que reutiliza el núcleo de Dolphin
(GPU, DSP, reloj e interrupciones emulados). Es un andamio temporal: sirve de referencia y para
seguir probando mientras se construye el runtime nativo, y se retirará.
En la Steam Deck va a 60 FPS en combate y en la demo de batalla. Lo consiguen dos parches a la
traducción de DolRecomp (`patches/DolRecomp/`), el salto del bucle ocioso del OS y el doble
núcleo de Dolphin (`docs/ANALISIS.md`, "hito 0").

La estructura y el `Makefile` vienen de
[ModernGekko-Template](https://github.com/ExpansionPak/ModernGekko-Template)
(commit `c2553a99`). Su README original está en `docs/PLANTILLA-ModernGekko.md`,
con las dependencias por sistema operativo y todas las variables del `Makefile`.

## Uso rápido

```sh
git clone --recurse-submodules https://github.com/Crosus97/gatcha-force.git
cd gatcha-force
mkdir iso   # ignorada por git
# copiar aquí "Gotcha Force (USA).iso"
tools/verify-iso.sh "iso/Gotcha Force (USA).iso"
make check
make run ISO="iso/Gotcha Force (USA).iso"
```

Las siguientes veces: `make run GAME=Gotcha-Force-USA`.

El primer `make` descarga los submódulos (ModernGekko trae varios cientos de MB del árbol de Dolphin)
y compila las herramientas. El pipeline completo todavía no se ha probado con este juego:
ver `docs/ROADMAP.md`.

## Mandos

Al arrancar, `gatcha-force` crea el perfil de GameCube para el mando conectado (Xbox,
PlayStation, Switch, Steam Deck y cualquiera que reconozca SDL3), en la carpeta de datos del
juego. Botones por letra: A→A, B→B, X→X, Y→Y, START→START, RB/R1→Z, gatillos→L/R, stick
izquierdo→stick, stick derecho→stick C, cruceta→cruceta. Para salir del juego con el mando:
**View/Back + LB/L1** mantenidos un segundo.

`gatcha-force --input-test` lista los mandos y dice a qué botón de GameCube va cada botón que
pulsas.

## Documentación

- `docs/ANALISIS.md`: análisis del disco y del ejecutable, prueba de recompilación, mandos y
  controles del juego.
- `docs/PRUEBA-STEAMDECK.md`: cómo probar una release en la Deck.
- `patches/README.md`: parches propios sobre los submódulos.
- `docs/ENTORNO.md`: entorno de desarrollo, para montar el proyecto en otra máquina (Windows, WSL y Deck).
- `docs/ROADMAP.md`: fases del proyecto y estado.
- `docs/RUNTIME-NATIVO.md`: diseño del runtime nativo.
- `CLAUDE.md`: contexto para trabajar en el repo con Claude Code.

## Licencia

El código propio de Gatcha Force se distribuye bajo GPL-3.0-or-later (`LICENSE`).
DolRecomp y ModernGekko son GPL-3.0 (ModernGekko, GPL-3.0-or-later por derivar de Dolphin),
y el núcleo de Dolphin que incluye ModernGekko es GPL-2.0-or-later.
Cualquier binario que se distribuya enlazado con ModernGekko queda sujeto a la GPL-3.0.
Las releases llevan las licencias de todo lo que redistribuyen en `licenses/` y el resumen
en `THIRD-PARTY.md`.
*Gotcha Force* es propiedad de Capcom.

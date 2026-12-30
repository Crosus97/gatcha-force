# Gatcha Force

Port nativo no oficial de *Gotcha Force* (Capcom, GameCube, 2003) a PC mediante recompilación estática.

*Unofficial native PC port of Gotcha Force (GameCube) for Linux and Steam Deck. You need your own disc image (USA, `GG4E08`);
nothing from the game is included. Downloads and notes in English: [Releases](https://github.com/Crosus97/gatcha-force/releases).*

## How to play / Cómo jugar

**English**

1. You need your own disc image of *Gotcha Force* (USA), disc ID `GG4E08`, as `.iso`. RVZ and GCZ are not supported yet.
2. In [RecompLauncher](https://recomplauncher.com), install Gatcha Force and pick your `.iso`. The first time, your machine
   builds the game from it: about 7 and a half minutes on a Steam Deck. Keep the `.iso`: the game reads it while you play.
3. Press Play. On a Steam Deck, View opens the settings menu. There is no Windows download yet.

**Something went wrong?** [Open an issue](https://github.com/Crosus97/gatcha-force/issues/new/choose) and attach the newest
report from the `fallos/` folder (`fallo-DATE.txt`) or, if there is none, `logs/juego.log`. With RecompLauncher, both folders
are in `recompdata/`, inside the game's folder. Reports contain paths from your computer, which may include your user name.
Never attach your disc image.

**Español**

1. Necesitas tu propia imagen del disco de *Gotcha Force* (USA), ID `GG4E08`, en `.iso`. RVZ y GCZ aún no valen.
2. En [RecompLauncher](https://recomplauncher.com), instala Gatcha Force y elige tu `.iso`. La primera vez, tu máquina
   construye el juego a partir de ella: unos 7 minutos y medio en la Steam Deck. Conserva la `.iso`: el juego la lee al jugar.
3. Pulsa Jugar. En la Steam Deck, View abre el menú de ajustes. Aún no hay descarga para Windows.

**¿Algo ha fallado?** [Abre una issue](https://github.com/Crosus97/gatcha-force/issues/new/choose) y adjunta el informe más
reciente de la carpeta `fallos/` (`fallo-FECHA.txt`) o, si no hay, `logs/juego.log`. Con RecompLauncher, las dos carpetas están
en `recompdata/`, dentro de la del juego. Los informes llevan rutas de tu equipo, que pueden incluir tu nombre de usuario.
No adjuntes nunca la ISO.

> **No game data, not affiliated.** This project includes nothing from the game: no disc image, code, textures, audio or
> video. It is a fan project, not affiliated with, endorsed or sponsored by Capcom or Nintendo. *Gotcha Force* and GameCube
> belong to their respective owners.
>
> **Sin datos del juego y sin afiliación.** Este proyecto no incluye nada del juego: ni imagen de disco, ni código, ni
> texturas, ni audio, ni vídeo. Es un proyecto de aficionados, sin afiliación, aprobación ni patrocinio de Capcom ni de
> Nintendo. *Gotcha Force* y GameCube pertenecen a sus respectivos dueños.

## Estado

**Versión actual: 0.1.3 (alfa), para Linux x86_64 y Steam Deck.** Puede fallar.

- **Funciona:** combates a 60 FPS en la Deck, sonido, vídeos, mando, teclado y guardado. Trae un menú de ajustes dentro del
  juego, y dibuja los textos, los menús y el HUD más nítidos que el original. Si quieres, genera
  texturas HD en tu máquina a partir de tu disco (menú de ajustes, «Generar texturas HD»).
- **Falta:** vibración, panorámico y la versión para Windows, que ya compila y funciona, pero aún no tiene descarga.
- **Sin probar:** una historia completa de principio a fin.

El repositorio no contiene ningún dato del juego. Hace falta un dump propio del disco (`GG4E08`, versión USA, revisión 0),
y es lo único que necesita el proyecto. Todo, incluidas las mejoras, se construye en tu máquina a partir de él: no hace
falta BIOS de GameCube, ni ficheros de otros juegos, ni packs de texturas o audio de terceros.

## Cómo funciona

Es un port nativo, no un emulador:

1. [DolRecomp](https://github.com/ExpansionPak/DolRecomp) traduce a C el código PowerPC del juego, y tu máquina lo compila.
2. Las funciones del SDK de GameCube que hablan con el hardware (sistema, disco, mandos, tarjeta, audio, vídeo) se
   sustituyen por versiones nativas, en `runtime/`.
3. [aurora](https://github.com/encounter/aurora) traduce las órdenes gráficas del juego a Vulkan o D3D12. El sonido lo mezcla un mezclador propio.
4. No se emula el hardware de la consola: ni GPU, ni DSP, ni reloj de ciclos.

El diseño está en `docs/RUNTIME-NATIVO.md`. Las versiones 0.0.x iban sobre
[ModernGekko](https://github.com/ExpansionPak/ModernGekko), que reutiliza el núcleo de Dolphin; ahora solo sirve para comparar
resultados y no va en la release. La estructura inicial y el `Makefile` vienen de
[ModernGekko-Template](https://github.com/ExpansionPak/ModernGekko-Template) (commit `c2553a99`).

## Instalar

Lo más cómodo es [RecompLauncher](https://recomplauncher.com): descarga la release, te pide la ISO y prepara el juego. La
primera vez compila durante unos minutos (unos 7 y medio en la Deck).

A mano, con la descarga de [Releases](https://github.com/Crosus97/gatcha-force/releases): `<datos>` es la carpeta donde quieres el juego compilado y las partidas:

```sh
./gatcha-force --prepare "--game=<tu ISO>" --data <datos>
./gatcha-force --data <datos>
```

La ISO hace falta también para jugar. Para montar la release desde el código:

```sh
git clone --recurse-submodules https://github.com/Crosus97/gatcha-force.git
cd gatcha-force
python3 tools/fetch-toolchain.py
make tarball        # dist/GatchaForce-<versión>-Linux-x64.tar.xz
```

Las dependencias de compilación están en `docs/ENTORNO.md`.

## Mandos

Mando en el puerto 1, por posición de los botones: abajo→A, derecha→B, izquierda→X, arriba→Y (en los de
Xbox y en la Steam Deck coinciden las letras), START→START, RB/R1→Z, gatillos→L/R, stick izquierdo→stick,
stick derecho→stick C, cruceta→cruceta. **Select + R1** enseña los datos de rendimiento (F1 en el teclado).

**Menú de ajustes:** pulsa y suelta Select (View en la Deck), o Esc o F2. El juego se para mientras está abierto.

Teclado: WASD palanca, flechas cruceta, TFGH palanca C, K o espacio A, J B, L X, I Y, U L, O R, P Z,
Intro START.

## Partidas

En `<datos>/user/GC/USA/Card A`, un `.gci` por partida, como en Dolphin. Para traer una de Dolphin, copia ahí
el `.gci`, o usa `./gatcha-force --data <datos> --importar <fichero .gci o .raw>`. La partida que se
sustituye queda en `sustituidas/`.

## Documentación

- `docs/ANALISIS.md`: análisis del disco y del ejecutable, prueba de recompilación, mandos y
  controles del juego.
- `docs/PRUEBA-STEAMDECK.md`: cómo probar una release en la Deck.
- `patches/README.md`: parches propios sobre los submódulos.
- `docs/ENTORNO.md`: entorno de desarrollo, para montar el proyecto en otra máquina (Windows, WSL y Deck).
- `docs/ROADMAP.md`: estado y lo que viene.
- `docs/HISTORIAL.md`: lo anterior a la 0.1.2.
- `docs/RUNTIME-NATIVO.md`: diseño del runtime nativo.
- `CLAUDE.md`: contexto para trabajar en el repo con Claude Code.

## Licencia

El código propio de Gatcha Force se distribuye bajo GPL-3.0-or-later (`LICENSE`).
DolRecomp y ModernGekko son GPL-3.0 (ModernGekko, GPL-3.0-or-later por derivar de Dolphin),
y el núcleo de Dolphin que incluye ModernGekko es GPL-2.0-or-later.
Las releases llevan las licencias de todo lo que redistribuyen en `licenses/` y el resumen
en `THIRD-PARTY.md`.
*Gotcha Force* es propiedad de Capcom.

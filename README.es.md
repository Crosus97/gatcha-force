<img src="packaging/icono/gatcha-force-512.png" alt="" width="128" align="right">

# Gatcha Force

[English](README.md) | **Español**

Port nativo no oficial de *Gotcha Force* (Capcom, GameCube, 2003) a PC, para Windows, Linux y Steam Deck. No es un emulador: tu
propia máquina traduce el código del juego a partir de la imagen de tu disco y lo compila.

**Estado: beta (0.4.0).** El juego es jugable. Puede tener fallos.

> **Sin datos del juego y sin afiliación.** Este proyecto no incluye nada del juego: ni imagen de disco, ni código, ni
> texturas, ni audio, ni vídeo. Es un proyecto de aficionados, sin afiliación, aprobación ni patrocinio de Capcom ni de
> Nintendo. *Gotcha Force* y GameCube pertenecen a sus respectivos dueños.

## Cómo jugar

1. Necesitas tu propia imagen del disco de *Gotcha Force* (USA), ID `GG4E08`, en `.iso`, `.rvz` o `.gcz`. Las de otras regiones no valen.
2. En [RecompLauncher](https://recomplauncher.com), instala Gatcha Force y elige tu imagen. La primera vez, tu máquina construye
   el juego a partir de ella: unos 7 minutos y medio en la Steam Deck.
3. Pulsa Jugar. Conserva la imagen del disco: el juego la lee mientras juegas.

En Windows, instálalo en una carpeta de ruta corta, como `C:\Games`: muchos equipos no admiten rutas de más de 260 caracteres.

En la Steam Deck va en el modo juego con sus propios controles. **View** abre el menú de ajustes, desde donde también se sale.

Hace falta uno de estos sistemas, siempre de 64 bits:
- **Windows** 10 versión 1903 o posterior, o Windows 11, y una tarjeta gráfica con Direct3D 12 o Vulkan. La versión de Windows es una beta: por ahora solo se ha probado en un portátil, con Windows 11 y gráficas NVIDIA T600 e Intel UHD.
- **Linux** x86_64 con glibc 2.39 o posterior (SteamOS y Ubuntu 24.04 la tienen) y una tarjeta gráfica con Vulkan.

**Si Windows lo bloquea.** Smart App Control, una función de Windows 11, impide abrir programas sin firma que no conoce. Gatcha Force compila parte del juego
en tu PC, y esa parte no puede llevar firma. Para comprobarlo, abre Seguridad de Windows → Control de aplicaciones y navegador → Smart App Control. No admite
excepciones para un solo programa: para jugar habría que apagarlo. Es decisión tuya, porque protege todo el PC.
[Según Microsoft](https://support.microsoft.com/en-us/windows/smart-app-control-frequently-asked-questions-285ea03d-fa88-4d56-882e-6698afdb7003), con las actualizaciones recientes se puede volver a activar sin reinstalar Windows.

<details>
<summary>Sin RecompLauncher</summary>

Descarga la [última versión](https://github.com/Crosus97/gatcha-force/releases), descomprímela y ejecuta esto. `<datos>` es la
carpeta donde quieres el juego compilado y las partidas:

```sh
./check-system.sh
./gatcha-force --prepare "--game=<tu imagen del disco>" --data <datos>
./gatcha-force --data <datos>
```

En Windows, en PowerShell:

```powershell
.\gatcha-force.exe --prepare "--game=<tu imagen del disco>" --data <datos>
.\gatcha-force.exe --data <datos>
```
</details>

## Qué funciona y qué falta

**Funciona:**
- Combates a 60 FPS en la Steam Deck, sonido, vídeos y guardado.
- Mando, con vibración, y teclado, con reasignación de botones. La vibración empieza apagada: se activa en el menú, en Controls.
- Menú de ajustes dentro de la tele del juego, en inglés: imagen, volumen de 0 a 100, vibración y más. Lo que pone
  «Coming soon» todavía no hace nada.
- Guardar y cargar sin ventanas de la Memory Card.
- Textos, menús y HUD más nítidos que los originales, y texturas HD opcionales, hechas en tu máquina a partir de tu disco.

**Falta:**
- Panorámico: la imagen es 4:3.

**Problemas conocidos y cosas sin probar:**
- Puede haber pausas cortas la primera vez que aparecen algunos efectos ([#12](https://github.com/Crosus97/gatcha-force/issues/12)).
- Nadie ha probado una historia completa de principio a fin, ni más de un mando.

## Controles

| GameCube | Mando | Teclado |
|---|---|---|
| A, B, X, Y | Botones de abajo, derecha, izquierda y arriba (A, B, X, Y en Xbox y Steam Deck) | K o espacio, J, L, I |
| Palanca, palanca C, cruceta | Palanca izquierda, palanca derecha, cruceta | WASD, TFGH, flechas |
| L, R, Z | Gatillo izquierdo, gatillo derecho, RB/R1 | U, O, P |
| START | Start / Menu | Intro |
| Menú de ajustes | Select / View | Esc o F2 |
| Datos de rendimiento | Select + R1 | F1 |

## Tus ficheros

Con RecompLauncher está todo en `recompdata/`, dentro de la carpeta del juego. Sin él, en tu carpeta de `--data`.

| Qué | Dónde |
|---|---|
| Partidas, un `.gci` cada una, como en Dolphin | `user/GC/USA/Card A/` |
| Ajustes | `config/ajustes.ini` |
| Registros de las 20 últimas sesiones, una carpeta por sesión | `logs/<fecha_hora>/`, por ejemplo `logs/2027-01-01_23-40-12/` |
| · Lo que escribe el juego | `juego.log` |
| · Informe, solo si ha fallado | `fallo.log` |
| · Rendimiento, una línea por segundo | `rendimiento.csv` |
| Texturas HD | `texturas-hd/` |

Para traer una partida de Dolphin, copia su `.gci` a la carpeta de partidas.

## Informar de un fallo

En RecompLauncher, en la página del juego: **Player Reports → Write a Report**. Si no lo usas,
[abre una issue](https://github.com/Crosus97/gatcha-force/issues/new/choose), en español o en inglés.

Adjunta el `fallo.log` de la carpeta más reciente de `logs/` o, si no hay, el `juego.log`. Gatcha Force quita tu nombre de usuario de las rutas que escribe ahí.
**No adjuntes nunca la imagen del disco ni ficheros sacados del juego.**

## Cómo funciona

1. [DolRecomp](https://github.com/ExpansionPak/DolRecomp) traduce a C el código PowerPC del juego, y tu máquina lo compila.
2. Las funciones del SDK de GameCube que hablan con el hardware (sistema, disco, mandos, tarjeta de memoria, audio, vídeo) se
   sustituyen por versiones nativas, en `runtime/`.
3. [aurora](https://github.com/encounter/aurora) traduce las órdenes gráficas del juego a Direct3D 12 o Vulkan. El sonido lleva un mezclador propio.

Para compilarlo desde el código, [docs/ENTORNO.md](docs/ENTORNO.md). Lo que viene después está en [docs/ROADMAP.md](docs/ROADMAP.md).

## Licencia

El código propio de Gatcha Force es GPL-3.0-or-later (`LICENSE`). Las releases llevan las licencias de todo lo que redistribuyen
en `licenses/`, con un resumen en `THIRD-PARTY.md`.

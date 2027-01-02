<img src="packaging/icono/gatcha-force-512.png" alt="" width="128" align="right">

# Gatcha Force

**English** | [Español](README.es.md)

Unofficial native PC port of *Gotcha Force* (Capcom, GameCube, 2003) for Windows, Linux and Steam Deck. It is not an emulator:
your own machine translates the game's code from your disc image and compiles it.

**Status: beta (0.4.0).** The game is playable. Expect some bugs.

> **No game data, not affiliated.** This project includes nothing from the game: no disc image, code, textures, audio or
> video. It is a fan project, not affiliated with, endorsed or sponsored by Capcom or Nintendo. *Gotcha Force* and GameCube
> belong to their respective owners.

## How to play

1. You need your own disc image of *Gotcha Force* (USA), disc ID `GG4E08`, as `.iso`, `.rvz` or `.gcz`. Other regions don't work.
2. In [RecompLauncher](https://recomplauncher.com), install Gatcha Force and pick your disc image. The first time, your machine
   builds the game from it: about 7 and a half minutes on a Steam Deck.
3. Press Play. Keep the disc image: the game reads it while you play.

On Windows, install it in a folder with a short path, such as `C:\Games`: many PCs don't allow paths of more than 260 characters.

On a Steam Deck it works in Game Mode with the built-in controls. **View** opens the settings menu, where you can also quit; it is the same one as in OPTION.

You need one of these, always 64-bit:
- **Windows** 10 version 1903 or newer, or Windows 11, and a graphics card with Direct3D 12 or Vulkan. The Windows version is a beta: so far it has only been tested on one laptop, with Windows 11 and NVIDIA T600 and Intel UHD graphics.
- **Linux** x86_64 with glibc 2.39 or newer (SteamOS and Ubuntu 24.04 have it) and a graphics card with Vulkan.

**If Windows blocks it.** Smart App Control, a Windows 11 feature, stops unsigned programs it doesn't know. Gatcha Force compiles part of the game on
your PC, and that part can't be signed. To check it, open Windows Security → App & browser control → Smart App Control. It has no exceptions for a single
program: to play you would have to turn it off. That is your decision, because it protects the whole PC.
[According to Microsoft](https://support.microsoft.com/en-us/windows/smart-app-control-frequently-asked-questions-285ea03d-fa88-4d56-882e-6698afdb7003), with recent updates it can be turned back on without reinstalling Windows.

<details>
<summary>Without RecompLauncher</summary>

Download the [latest release](https://github.com/Crosus97/gatcha-force/releases), unpack it and run, with `<data>` being the
folder where you want the compiled game and your saves:

```sh
./check-system.sh
./gatcha-force --prepare "--game=<your disc image>" --data <data>
./gatcha-force --data <data>
```

On Windows, in PowerShell:

```powershell
.\gatcha-force.exe --prepare "--game=<your disc image>" --data <data>
.\gatcha-force.exe --data <data>
```
</details>

## What works and what doesn't

**Works:**
- Battles at 60 FPS on a Steam Deck, sound, videos and saves.
- Controller, with rumble, and keyboard, with button remapping. Vibration starts off: turn it on in the menu, Controls.
- Settings menu inside the game's own TV, in English: picture, volume from 0 to 100, vibration and more. Options marked
  "Coming soon" do nothing yet.
- Saving and loading without Memory Card windows.
- Sharper text, menus and HUD than the original, and optional HD textures made on your machine from your own disc.

**Missing:**
- Widescreen: the picture is 4:3.

**Known problems and things not tested:**
- Short freezes can happen the first time some effects appear ([#12](https://github.com/Crosus97/gatcha-force/issues/12)).
- Nobody has tested a whole story from start to finish, or more than one controller.

## Controls

| GameCube | Controller | Keyboard |
|---|---|---|
| A, B, X, Y | Bottom, right, left and top buttons (A, B, X, Y on Xbox and Steam Deck) | K or Space, J, L, I |
| Stick, C stick, D-pad | Left stick, right stick, D-pad | WASD, TFGH, arrows |
| L, R, Z | Left trigger, right trigger, RB/R1 | U, O, P |
| START | Start / Menu | Enter |
| Settings menu | Select / View | Esc or F2 |
| Performance data | Select + R1 | F1 |

## Your files

With RecompLauncher everything is in `recompdata/`, inside the game's folder. Without it, in your `--data` folder.

| What | Where |
|---|---|
| Saves, one `.gci` each, as in Dolphin | `user/GC/USA/Card A/` |
| Settings | `config/ajustes.ini` |
| Logs of the last 20 sessions, one folder each | `logs/<date_time>/`, for example `logs/2027-01-01_23-40-12/` |
| · What the game wrote | `juego.log` |
| · Crash report, only if it crashed | `fallo.log` |
| · Performance, one line per second | `rendimiento.csv` |
| HD textures | `texturas-hd/` |

To bring a save from Dolphin, copy its `.gci` to the saves folder.

## Report a bug

In RecompLauncher, on the game's page: **Player Reports → Write a Report**. If you don't use it,
[open an issue](https://github.com/Crosus97/gatcha-force/issues/new/choose), in English or Spanish.

Attach `fallo.log` from the newest folder in `logs/` or, if there is none, `juego.log`. Gatcha Force takes your user name out of the paths it writes there.
**Never attach your disc image or files taken from the game.**

## How it works

1. [DolRecomp](https://github.com/ExpansionPak/DolRecomp) translates the game's PowerPC code to C, and your machine compiles it.
2. The GameCube SDK functions that talk to the hardware (system, disc, controllers, memory card, audio, video) are replaced by
   native ones, in `runtime/`.
3. [aurora](https://github.com/encounter/aurora) turns the game's graphics commands into Direct3D 12 or Vulkan. The sound has its own mixer.

To build it from source, see [docs/ENTORNO.md](docs/ENTORNO.md). The documentation in `docs/` is in Spanish; what comes next is
in [docs/ROADMAP.md](docs/ROADMAP.md).

## License

Gatcha Force's own code is GPL-3.0-or-later (`LICENSE`). Releases include the licenses of everything they redistribute in
`licenses/`, with a summary in `THIRD-PARTY.md`.

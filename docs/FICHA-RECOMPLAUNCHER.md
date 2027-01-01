# Ficha de RecompLauncher

Textos y datos para enviar Gatcha Force al catálogo público de [RecompLauncher](https://recomplauncher.com/submit). El envío y el informe
de VirusTotal los hace el usuario desde su cuenta. Textos para la **0.4.0 (beta)**; los publicados son los de la 0.3.0.

## Resumen (máximo 160 caracteres)

> Gotcha Force (GameCube) running natively on Windows, Linux and Steam Deck, built on your PC from your own disc. Optional HD textures. Beta.

## Descripción

> Gatcha Force is an unofficial native port of Gotcha Force to Windows, Linux and Steam Deck. It is not an emulator: your PC translates and compiles the game from your own disc image.
>
> **Works:** battles at 60 FPS on Steam Deck, sound, videos, controller with rumble, keyboard, button remapping and saves. Settings menu inside the game's own TV, volume from 0 to 100, no Memory Card windows, sharper text and HUD, and optional HD textures made on your PC from your disc.
>
> **Not yet:** widescreen. The Windows version is still in development. Short freezes can happen the first time some effects appear. A full story playthrough has not been tested.
>
> **Rumble** starts off: turn it on in OPTION > Controls.
>
> **You need:** your own Gotcha Force (USA) disc image, GG4E08, as .iso, .rvz or .gcz. Keep it: the game reads it while you play. The first setup takes about 7 and a half minutes on a Steam Deck.
>
> **Windows 11:** Smart App Control may block the game, because part of it is compiled on your PC and can't be signed. To check it: Windows Security > App & browser control > Smart App Control. It has no exceptions for a single program: to play you would have to turn it off. That is your decision, because it protects the whole PC.
>
> No game data included. Not affiliated with Capcom or Nintendo.

## Otros campos

- **Créditos:** DolRecomp (ExpansionPak), aurora (encounter), Real-CUGAN y PBRify.
- **Características:** solo «60 FPS» y «Controller support».
- **IA:** «Yes», «Code» y «Writing». El formulario lo pregunta y avisa de que miran el GitHub; los commits hasta el 1-1-2027 llevan la coautoría de Claude. Quitar la firma no cambia esta respuesta.
- **Icono:** `packaging/icono/gatcha-force-512.png`, aprobado por el usuario el 31-12-2026. Dibujo propio, con un robot parecido a Red.

## Capturas (de 1 a 4, del juego en marcha y no de menús)

Hechas el 31-12-2026 en el portátil, a 1400×980, con texturas HD x4 y textos x4. Están fuera del repo, en la carpeta de imágenes del
usuario (`gatcha-force-catalogo`). Nunca se suben al repo.

1. Combate en el jardín: disparo, HUD y texturas HD. La primera.
2. Combate con «FIGHT!» y el HUD nítido.
3. Primer plano de un borg en la demo de batalla.
4. Combate con disparo y «3 HIT».

## VirusTotal

Antes de publicar, el usuario sube los dos ficheros, el `.tar.xz` de Linux y el `.zip` de Windows (`docs/PUBLICAR.md`). En Releases tienen que quedar los mismos: lo comprueban.

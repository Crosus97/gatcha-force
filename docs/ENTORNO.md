# Entorno de desarrollo

Cómo montar el proyecto en otra máquina. Se trabaja en un PC con Windows y WSL: el runtime nativo se
compila en los dos, se prueba en Windows y se mide en la Steam Deck. Para jugar no hace falta nada de esto.

`<repo-win>` y `<repo-wsl>` son las carpetas de los dos clones. Elige rutas sin espacios.

## Qué hay que llevar aparte (no está en el repo)

| Qué | Dónde va | De dónde sale |
|---|---|---|
| ISO de Gotcha Force (USA), `GG4E08` rev. 0 | `iso/` de cada clone | Tu copia del disco. Es el único dato del juego |
| `local.mk` | Raíz del clone de WSL | Se escribe a mano (abajo) |
| Ficheros de desarrollo (sección 17.5) | `~/.local/share/gatcha-force-dev/` | Se descargan (abajo) |
| Claves SSH y acceso a GitHub | Tu usuario | Mejor crear unas nuevas que copiarlas |

`build/`, `dist/` y `extracted/` se regeneran: no hace falta copiarlos. Antes de dejar la máquina vieja,
comprueba con `git status` y `git log origin/<rama>..` que no queda nada sin subir en ninguno de los dos clones.

## 1. Windows

- **Git para Windows.**
- **Visual Studio 2022** o sus Build Tools, con estos componentes: herramientas de C++ x64 (MSVC v143), SDK de
  Windows, herramientas de CMake (traen Ninja) y compilador Clang para Windows. No hace falta añadirlos al
  `PATH`: el script los encuentra.
- Controlador de la gráfica con D3D12.

En PowerShell:

```powershell
git clone --branch runtime/m0 https://github.com/Crosus97/gatcha-force.git <repo-win>   # la rama en la que se trabaje
cd <repo-win>
git submodule update --init lib/aurora lib/DolRecomp
mkdir iso                    # copia aquí la ISO
powershell -NoProfile -ExecutionPolicy Bypass -File tools\win\build.ps1 -Check
powershell -NoProfile -ExecutionPolicy Bypass -File tools\win\build.ps1 -Compiler clang-cl -CMakeArgs "-DGATCHA_ISO=<repo-win>/iso/Gotcha Force (USA).iso"
.\build\win-clang-cl\gatcha-runtime.exe
```

- La rama se elige al clonar, no después con `git switch`: `main` aún no tiene `.gitattributes`, así que Git
  saca sus ficheros con CRLF, y los que son iguales en las dos ramas se quedan así al cambiar. El síntoma es
  `patch does not apply` al configurar. `git ls-files --eol` los lista (`w/crlf` con `eol=lf`); sin cambios
  locales, se arregla borrándolos y con `git checkout -- <ficheros>`.
- `-Check` dice qué herramienta falta. `GATCHA_ISO` solo se pasa la primera vez: queda guardado en `build\`.
- La primera configuración descarga Dawn, SDL3, nod y otras dependencias de aurora: hace falta red.
- El código del juego se traduce y se compila en tu máquina a partir de la ISO.

## 2. WSL (Ubuntu 24.04)

```sh
sudo apt-get update
# Compilar el runtime (las de SDL3 son las mismas que instala .github/workflows/runtime.yml)
sudo apt-get install -y build-essential git cmake ninja-build pkg-config python3 rsync openssh-client \
  libasound2-dev libpulse-dev libpipewire-0.3-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
  libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libdrm-dev libgbm-dev libgl1-mesa-dev \
  libgles2-mesa-dev libegl1-mesa-dev libdbus-1-dev libibus-1.0-dev libudev-dev libwayland-dev libdecor-0-dev
# Solo para ModernGekko, la referencia (docs/PLANTILLA-ModernGekko.md)
sudo apt-get install -y libevdev-dev libgtk-3-dev libsystemd-dev libbluetooth-dev

git clone --recurse-submodules https://github.com/Crosus97/gatcha-force.git <repo-wsl>
cd <repo-wsl>
git switch runtime/m0 && git submodule update --init --recursive
mkdir -p iso                 # copia aquí la ISO
tools/verify-iso.sh "iso/Gotcha Force (USA).iso"

cmake -S runtime -B build/linux-runtime -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DGATCHA_ISO="$PWD/iso/Gotcha Force (USA).iso"
cmake --build build/linux-runtime --target gatcha-runtime
```

- Clona dentro del sistema de ficheros de WSL, no en `/mnt/c`: compila mucho más rápido.
- Compilar el código del juego usa mucha memoria (unos 350 MB por trabajo). Si WSL se queda corto, limita los
  trabajos con `export CMAKE_BUILD_PARALLEL_LEVEL=14` antes de compilar. `-j` no basta: no llega al `ninja`
  interno que compila el módulo, que usa todos los hilos.
- En WSL se comprueba que compila y arranca. La gráfica se prueba en Windows y en la Deck.
- Si miras desde WSL el clone de Windows, `lib/aurora` puede salir lleno de cambios que solo son finales de
  línea: `git -C <repo-win>/lib/aurora config core.autocrlf true`.

**Referencia (ModernGekko).** Solo para comparar, y solo en Linux. `make` aplica los parches de `patches/`:

```sh
make check
make recompile ISO="iso/Gotcha Force (USA).iso"   # herramientas, extracción y módulo
```

Lanza las medidas de una en una: varias a la vez pueden agotar la memoria de WSL.
Es normal que `git status` marque `lib/ModernGekko` como modificado: es el parche aplicado.

## 3. Ficheros de desarrollo (sección 17.5 de `RUNTIME-NATIVO.md`)

Los usan las herramientas de `tools/sdkmap/` para identificar funciones del SDK. No hacen falta para
compilar ni se suben al repo.

```sh
d=~/.local/share/gatcha-force-dev; mkdir -p "$d"
curl -fsSL -o "$d/GALE01_symbols.txt" https://raw.githubusercontent.com/Hero88go/melee-unlocked/33acc95ece7fb945d1578cc7765484854d2268ec/port/recomp/GALE01_symbols.txt
curl -fsSL -o "$d/totaldb.dsy" https://raw.githubusercontent.com/dolphin-emu/dolphin/b4b80e1be97781ceb5f7581abd854588252e867c/Data/Sys/totaldb.dsy
cd "$d" && sha256sum -c <<'EOF'
3bd42223ca10de711e8467730c508e85dd9a2c22cca58d34df77a6947d5f16ed  GALE01_symbols.txt
09fb4a167946dbdfee5890c0f027e40b3eacbb6cc5ee9184adeb9d1a81c2c0aa  totaldb.dsy
EOF
```

## 4. Steam Deck por SSH

En la Deck, en modo escritorio, desde Konsole:

```sh
passwd                                # si el usuario aún no tiene contraseña
sudo systemctl enable --now sshd
ip -brief address                     # la dirección de la red local
```

En WSL:

```sh
ssh-keygen -t ed25519                 # si aún no tienes clave
ssh-copy-id <usuario>@<ip-de-la-deck>
ssh -o BatchMode=yes <usuario>@<ip-de-la-deck> true && echo ok
printf 'DECK = <usuario>@<ip-de-la-deck>\n' > local.mk
```

- `local.mk` no se versiona, y la dirección no debe aparecer en documentos, registros ni commits. Conviene
  reservarla en el router; si cambia, el síntoma es `No route to host`, igual que con la Deck suspendida.
- Todo lo de desarrollo va a `~/gatcha-force-dev` en la Deck. No se toca la instalación de RecompLauncher.
- `make deck-sync`, `make deck-run` y `make deck-bench` son para ModernGekko (`tools/deck/deck.sh`).
- El runtime nativo se copia tal cual desde `build/linux-runtime`: `gatcha-runtime`, `font_ansi.bin` y su
  licencia, más la ISO. En la Deck hay que pasarle `--iso`.
- `perf` ya viene en SteamOS.

## 5. Comprobar que todo está bien

1. `tools/verify-iso.sh` termina en `OK`.
2. En Windows, el runtime llega al título con música.
3. En WSL compila `gatcha-runtime`.
4. La orden de `ssh` de arriba responde `ok`.

Demo de combate repetible, con sus tiempos en un CSV (`docs/RUNTIME-NATIVO.md`, 17.21 a 17.23):

```sh
gatcha-runtime --console devkit --guion "600:UP,660:A" --semilla 0x1234 --tiempos tiempos.csv
```

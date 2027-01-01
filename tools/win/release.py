#!/usr/bin/env python3
"""Monta la release de Windows: dist/win/gatcha-force y dist/GatchaForce-<versión>-Windows-x64.zip.

Uso (en Windows, con lo que pide tools/win/dependencias.py):
    python tools/win/release.py --version 0.4.0 [--etapa beta] [--deps CARPETA] [--build CARPETA] [--toolchain CARPETA]

Solo lleva herramientas: no necesita la ISO ni deja entrar nada del juego. Los programas con símbolos van a
dist/simbolos/GatchaForce-<versión>.zip, para leer la pila de los informes de fallo con tools/win/pila.py: se guardan, no se publican. Comprueba que no falte ningún fichero, que nada pida
DLL que no van en el paquete ni son de Windows, y que no haya rutas de este PC dentro de nuestros programas.
"""
import argparse, hashlib, re, shutil, subprocess, sys, zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
FECHA = (1980, 1, 1, 0, 0, 0)  # en el .zip: el mismo contenido da el mismo fichero
SISTEMA = re.compile(r"(?i)^(api-ms-win-.*|kernel32|ntdll|user32|gdi32|advapi32|shell32|ole32|oleaut32|ws2_32|userenv|bcrypt|"
                     r"bcryptprimitives|dxgi|d3d12|dbghelp|winmm|imm32|version|setupapi|ucrtbase|shlwapi|crypt32|psapi|rpcrt4|uuid)\.dll$")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--version", required=True)
    p.add_argument("--etapa", default="beta")
    p.add_argument("--deps", type=Path, default=REPO / "build/win-deps")
    p.add_argument("--build", type=Path, default=REPO / "build/win-release")
    p.add_argument("--toolchain", type=Path, default=REPO / "build/deps")
    a = p.parse_args()
    deps, b, tc = a.deps.resolve(), a.build.resolve(), a.toolchain.resolve() / "toolchain-windows"

    if not tc.exists():
        subprocess.run([sys.executable, str(REPO / "tools/fetch-toolchain.py"), "--plataforma", "windows", "--deps", str(tc.parent)], check=True)
    orden = (f"& '{REPO / 'tools/win/build.ps1'}' -Compiler llvm-mingw -Config Release -Deps '{deps}' -Salida '{b}' -CMakeArgs @("
             f"'-DGATCHA_RELEASE=ON','-DGATCHA_RELEASE_VERSION={a.version} ({a.etapa})','-DCMAKE_C_FLAGS=-g1','-DCMAKE_CXX_FLAGS=-g1')"
             "; exit $LASTEXITCODE")
    subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", orden], check=True)

    rel = REPO / "dist/win/gatcha-force"
    if rel.exists():
        shutil.rmtree(rel)

    def copia(src, dst):
        (rel / dst).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, rel / dst)

    def programa(src, dst):  # sin símbolos
        (rel / dst).parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(deps / "llvm-mingw/bin/llvm-strip.exe"), "-o", str(rel / dst), str(src)], check=True)
        con_simbolos.append(src)

    con_simbolos = []
    programa(b / "gatcha-force.exe", "gatcha-force.exe")
    for f in ("gatcha-runtime.exe", "gatcha-dol.exe", "gatcha-texturas.exe", "SDL3.dll", "libwebgpu_dawn.dll", "dxcompiler.dll",
              "libpng16.dll", "libzlib1.dll"):
        programa(b / f, f"bin/{f}")
    programa(b / "dolrecomp-build/dolrecomp.exe", "bin/dolrecomp.exe")
    for f in ("font_ansi.bin", "font_ansi-LICENSE.txt", "DroidSans.ttf", "LilitaOne-Regular.ttf", "LilitaOne-OFL.txt"):
        copia(b / f, f"bin/{f}")
    copia(REPO / "packaging/icono/gatcha-force-512.png", "bin/gatcha-force.png")
    for f in (REPO / "runtime/modelos").iterdir():
        copia(f, f"bin/modelos/{f.name}")
    for f in ("module/module_glue.c", "module/gg4e08_module.h", "sdk/GG4E08-hooks.txt"):
        copia(REPO / "runtime" / f, "module/" + Path(f).name)
    gx = REPO / "runtime/third_party/GXRuntime"
    for f in [*gx.glob("include/core/*.h"), *gx.glob("src/core/cpu*.[ch]")]:
        copia(f, "module/GXRuntime/" + f.relative_to(gx).as_posix())
    # El compilador va tal como sale de sus paquetes oficiales: ni sin símbolos ni comprimido.
    for f in tc.rglob("*"):
        if f.is_file():
            d = f.relative_to(tc).as_posix()
            copia(f, f"licenses/toolchain-{f.name}" if d.startswith("licenses/") else f"toolchain/{d}")

    copia(REPO / "recomplauncher.json", "recomplauncher.json")
    copia(REPO / "packaging/THIRD-PARTY-Windows.md", "THIRD-PARTY.md")
    copia(REPO / "LICENSE", "licenses/GPL-3.0.txt")
    copia(REPO / "lib/DolRecomp/LICENSE", "licenses/DolRecomp-LICENSE.txt")
    copia(REPO / "lib/aurora/LICENSE", "licenses/aurora-LICENSE.txt")
    copia(REPO / "runtime/third_party/bc7enc/LICENSE", "licenses/bc7enc-LICENSE.txt")
    for f in (REPO / "packaging/licenses").glob("*.txt"):
        if not f.name.startswith(("Dawn", "nod")):  # en Windows van los de lo que se ha compilado
            copia(f, f"licenses/{f.name}")
    for f in (deps / "inst").glob("*/licencias/*"):
        copia(f, f"licenses/{f.name}")
    for src, dst in (("imgui-src/LICENSE.txt", "imgui"), ("abseil-cpp-src/LICENSE", "abseil"), ("xxhash-src/LICENSE", "xxHash"),
                     ("ncnn-src/LICENSE.txt", "ncnn"), ("ncnn-src/glslang/LICENSE.txt", "glslang"), ("fmt-src/LICENSE", "fmt"),
                     ("tracy-src/LICENSE", "tracy"), ("nlohmann_json-src/LICENSE.MIT", "nlohmann-json"), ("png-src/LICENSE", "libpng"),
                     ("zlib-src/LICENSE.md", "zlib-ng"), ("zstd-src/LICENSE", "zstd"), ("freetype-src/LICENSE.TXT", "FreeType"),
                     ("freetype-src/docs/FTL.TXT", "FreeType-FTL")):
        copia(b / "_deps" / src, f"licenses/{dst}-LICENSE.txt")

    comprueba(rel, deps)
    salida = REPO / f"dist/GatchaForce-{a.version}-Windows-x64.zip"
    with zipfile.ZipFile(salida, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for f in sorted(x for x in rel.rglob("*") if x.is_file()):
            i = zipfile.ZipInfo("gatcha-force/" + f.relative_to(rel).as_posix(), FECHA)
            i.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(i, f.read_bytes(), compresslevel=9)
    simbolos = REPO / f"dist/simbolos/GatchaForce-{a.version}.zip"
    simbolos.parent.mkdir(parents=True, exist_ok=True)
    cabecera = (b / "generated/gatcha_version.hpp").read_text(encoding="utf8")
    with zipfile.ZipFile(simbolos, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("version.txt", "Gatcha Force {}, commit {}".format(*re.findall(r'GATCHA_(?:VERSION|COMMIT) "(.*)"', cabecera)))
        for f in con_simbolos:
            z.write(f, f.name)
    print(f"Símbolos, para guardar y no publicar: {simbolos}")
    total = sum(f.stat().st_size for f in rel.rglob("*") if f.is_file())
    print(f"{salida}\n{salida.stat().st_size} bytes ({total / 2**20:.0f} MiB sin comprimir)\n"
          f"SHA-256 {hashlib.sha256(salida.read_bytes()).hexdigest()}")


def comprueba(rel, deps):
    mal = []
    # Cada texto que cita THIRD-PARTY.md tiene que estar, y no puede sobrar ninguno sin citar.
    citados = set(re.findall(r"`([\w.+-]+\.(?:txt|html))`", (rel / "THIRD-PARTY.md").read_text(encoding="utf8")))
    hay = {f.name for f in (rel / "licenses").iterdir()}
    mal += [f"licencia citada que falta: {f}" for f in sorted(citados - hay)] + [f"licencia sin citar: {f}" for f in sorted(hay - citados)]
    for f in rel.rglob("*"):
        if f.suffix.lower() in (".exe", ".dll"):
            r = subprocess.run([str(deps / "llvm-mingw/bin/llvm-readobj.exe"), "--coff-imports", str(f)], capture_output=True, text=True, check=True)
            for d in re.findall(r"(?m)^\s*Name: (\S+)$", r.stdout):
                if not SISTEMA.match(d) and not (f.parent / d).exists():
                    mal.append(f"{f.relative_to(rel)} pide {d}")
        if "toolchain" not in f.parts and f.is_file():
            for m in set(re.findall(rb"(?i)[a-z]:[\\/]users[\\/][^\\/\x00]{1,40}", f.read_bytes())):
                mal.append(f"{f.relative_to(rel)} lleva la ruta {m.decode('latin1')}")
        if re.search(r"(?i)(\.(iso|gcm|rvz|gcz|wbfs|dol|afs|adx|sfd|bnr|gci|raw|sav|tpl)$)|^chunk_|^generated|^recompdata", f.name):
            mal.append(f"nombre de datos del juego: {f.relative_to(rel)}")
    if mal:
        sys.exit("\n".join(["El paquete no vale:", *mal]))


if __name__ == "__main__":
    main()

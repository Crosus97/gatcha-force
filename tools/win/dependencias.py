#!/usr/bin/env python3
"""Dependencias del runtime de Windows, compiladas desde sus fuentes con llvm-mingw (docs/WINDOWS.md).

Uso (en Windows, con Python 3, git, y cmake y ninja en el PATH o con las Build Tools de Visual Studio):
    python tools/win/dependencias.py [--salida CARPETA] [-j N] [--solo dawn,sdl,nod]

Deja en CARPETA (por defecto, build/win-deps):
    llvm-mingw/   el compilador, sin tocar
    inst/dawn     webgpu_dawn y dxcompiler (Dawn y DXC, con patches/dawn/)
    inst/sdl      SDL3, con libusb dentro (adaptador de mandos de GameCube)
    inst/nod      nod
Ningún binario resultante necesita el runtime de Visual C++. Lo que ya está hecho no se repite: para rehacer
una dependencia, borra su carpeta de inst/. Cada una deja en inst/<nombre>/licencias los textos de lo que lleva
dentro, para la release (tools/win/release.py).
"""
import argparse, hashlib, os, re, shutil, subprocess, sys, urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TRIPLE = "x86_64-w64-mingw32"
DAWN = "1155e0ed531126f33a1279afa029349651ca1c93"  # el de lib/aurora/cmake/AuroraDependencyVersions.cmake
RUST = "1.101.0"
GH = "https://github.com/"
DESCARGAS = {  # nombre: (URL, SHA-256)
    "llvm-mingw.zip": (GH + "mstorsjo/llvm-mingw/releases/download/20261006/llvm-mingw-20261006-ucrt-x86_64.zip",
                       "317492c456aa27ee607a5919f1d2d38dcdc1112516a24d0bf4b00d078f52d17a"),
    "dawn.tar.gz": (GH + f"encounter/dawn/archive/{DAWN}.tar.gz",
                    "d0d291936d02a56b3b7e92e84e8b8c71db04a9c9e2b3a41cc6d7540cf13b4167"),
    "sdl.tar.gz": (GH + "libsdl-org/SDL/archive/refs/tags/release-3.4.20.tar.gz",
                   "5cb56d4223a41283f3c2baf6f1263fba171692409ae405a50417a7c8e7e28deb"),
    "libusb.tar.gz": (GH + "libusb/libusb/archive/refs/tags/v1.0.29.tar.gz",
                      "7c2dd39c0b2589236e48c93247c986ae272e27570942b4163cb00a060fcf1b74"),
    "nod.tar.gz": (GH + "encounter/nod/archive/refs/tags/v2.0.0-alpha.12.tar.gz",
                   "e696c90d37cbf9f1daf9edafca021c2a4006a9b9d7261af6f573f602522aa5cc"),
    "rustup-init.exe": ("https://static.rust-lang.org/rustup/dist/x86_64-pc-windows-gnu/rustup-init.exe",
                        "3363f8d4543cb7fc4fccd01acfd3cab48d17d6c2243e4fd8e8cc82db71ad5def"),
}
# Windows 10 1903 como mínimo (runtime/CMakeLists.txt usa lo mismo).
MINIMO = "-D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DNTDDI_VERSION=0x0A000007"
NOD_FUNCIONES = ",".join(f"compress-{c}-static" for c in ("bzip2", "lzma", "zlib", "zstd")) + ",threading"
LIBUSB = ["core", "descriptor", "hotplug", "io", "strerror", "sync", "os/events_windows", "os/threads_windows",
          "os/windows_common", "os/windows_usbdk", "os/windows_winusb"]
LIBUSB_CONFIG = """\
#define DEFAULT_VISIBILITY
#define ENABLE_LOGGING 1
#define PLATFORM_WINDOWS 1
#define PRINTF_FORMAT(a, b) __attribute__((format(gnu_printf, a, b)))
#define HAVE_STRUCT_TIMESPEC 1
#define _GNU_SOURCE 1
"""


def corre(*args, cwd=None, env=None):
    args = [str(a) for a in args]
    print("+", " ".join(args), flush=True)
    subprocess.run(args, cwd=cwd, env=env, check=True)


class Trabajo:
    def __init__(self, salida, hilos):
        self.out, self.hilos = salida, hilos
        self.dl, self.src, self.obj, self.inst = (salida / d for d in ("descargas", "src", "obj", "inst"))
        for d in (self.dl, self.src, self.obj, self.inst):
            d.mkdir(parents=True, exist_ok=True)
        self.env = dict(os.environ, RUSTUP_HOME=str(salida / "rustup"), CARGO_HOME=str(salida / "cargo"))
        if not shutil.which("cmake"):
            base = Path(os.environ.get("ProgramFiles(x86)", "")) / "Microsoft Visual Studio/2022"
            for c in base.glob("*/Common7/IDE/CommonExtensions/Microsoft/CMake"):
                self.env["PATH"] = os.pathsep.join([str(c / "CMake/bin"), str(c / "Ninja"), self.env["PATH"]])
        self.env["PATH"] = os.pathsep.join([str(salida / "llvm-mingw/bin"), self.env["PATH"]])
        self.cc, self.cxx = f"{TRIPLE}-clang.exe", f"{TRIPLE}-clang++.exe"

    def corre(self, programa, *args, cwd=None):
        corre(shutil.which(programa, path=self.env["PATH"]) or programa, *args, cwd=cwd, env=self.env)

    def baja(self, nombre):
        url, sha = DESCARGAS[nombre]
        f = self.dl / nombre
        if not f.exists():
            print("descargando", url, flush=True)
            tmp = f.with_suffix(".parte")
            with urllib.request.urlopen(url) as r, open(tmp, "wb") as w:
                shutil.copyfileobj(r, w)
            tmp.replace(f)
        with open(f, "rb") as r:
            real = hashlib.file_digest(r, "sha256").hexdigest()
        if real != sha:
            sys.exit(f"{f}: SHA-256 {real}, se esperaba {sha}")
        return f

    def extrae(self, nombre, destino):
        """Extrae en src/<destino> sin la carpeta de arriba. Siempre desde cero, para aplicar los parches una vez."""
        d = self.src / destino
        if d.exists():
            borra(d)
        d.mkdir(parents=True)
        # libusb trae un enlace simbólico (README.md), que en Windows pide permisos: no hace falta.
        self.corre(Path(os.environ["SystemRoot"]) / "System32/tar.exe", "-xf", self.baja(nombre), "-C", d,
                   "--strip-components=1", *(["--exclude=*/README.md"] if destino == "libusb" else []))
        return d

    def cmake(self, src, obj, prefijo, *opciones, destinos=()):
        self.corre("cmake", "-S", src, "-B", obj, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
                   f"-DCMAKE_C_COMPILER={self.cc}", f"-DCMAKE_CXX_COMPILER={self.cxx}",
                   f"-DCMAKE_RC_COMPILER={TRIPLE}-windres.exe", f"-DCMAKE_C_FLAGS={MINIMO}", f"-DCMAKE_CXX_FLAGS={MINIMO}",
                   "-DCMAKE_EXE_LINKER_FLAGS=-static", "-DCMAKE_SHARED_LINKER_FLAGS=-static", *opciones)
        self.corre("ninja", "-C", obj, "-j", self.hilos, *destinos)
        self.corre("cmake", "--install", obj, "--prefix", prefijo)

    def toolchain(self):
        if not (self.out / "llvm-mingw").exists():
            tmp = self.src / "llvm-mingw"
            tmp.mkdir(exist_ok=True)
            self.corre(Path(os.environ["SystemRoot"]) / "System32/tar.exe", "-xf", self.baja("llvm-mingw.zip"), "-C", tmp,
                       "--strip-components=1")
            tmp.replace(self.out / "llvm-mingw")

    def sdl(self):
        usb, o = self.extrae("libusb.tar.gz", "libusb"), self.obj / "libusb"
        o.mkdir(exist_ok=True)
        (o / "config.h").write_text(LIBUSB_CONFIG)
        for f in LIBUSB:
            self.corre(self.cc, "-O2", *MINIMO.split(), f"-I{o}", f"-I{usb / 'libusb'}", "-c", usb / f"libusb/{f}.c", "-o",
                       o / (Path(f).name + ".o"))
        pre = self.obj / "libusb-inst"
        (pre / "lib").mkdir(parents=True, exist_ok=True)
        (pre / "include").mkdir(exist_ok=True)
        self.corre("llvm-ar", "rcs", pre / "lib/libusb-1.0.a", *(o / (Path(f).name + ".o") for f in LIBUSB))
        shutil.copy(usb / "libusb/libusb.h", pre / "include")
        self.cmake(self.extrae("sdl.tar.gz", "sdl"), self.obj / "sdl", self.inst / "sdl", "-DSDL_SHARED=ON",
                   "-DSDL_STATIC=OFF", "-DSDL_LIBC=ON", "-DSDL_TESTS=OFF", "-DSDL_TEST_LIBRARY=OFF",
                   "-DSDL_HIDAPI_LIBUSB=ON", "-DSDL_HIDAPI_LIBUSB_SHARED=OFF", f"-DCMAKE_INCLUDE_PATH={(pre / 'include').as_posix()}",
                   f"-DCMAKE_LIBRARY_PATH={(pre / 'lib').as_posix()}")
        # SDL sigue sin libusb si no la encuentra: que no pase inadvertido.
        if b"libusb_" not in (self.inst / "sdl/bin/SDL3.dll").read_bytes():
            sys.exit("SDL3.dll ha quedado sin libusb")

    def nod(self):
        src = self.extrae("nod.tar.gz", "nod")
        if not (self.out / "rustup/toolchains" / f"{RUST}-x86_64-pc-windows-gnullvm").exists():
            self.corre(self.baja("rustup-init.exe"), "-y", "--no-modify-path", "--profile", "minimal", "--default-host",
                       "x86_64-pc-windows-gnullvm", "--default-toolchain", RUST)
        env = dict(self.env, CARGO_TARGET_X86_64_PC_WINDOWS_GNULLVM_LINKER=self.cc, CC=self.cc, AR="llvm-ar.exe",
                   CFLAGS=MINIMO, CARGO_TARGET_DIR=str(self.obj / "nod"))
        corre(self.out / "cargo/bin/cargo.exe", "build", "--locked", "--release", "-j", self.hilos, "-p", "nod-ffi",
              "--no-default-features", "--features", NOD_FUNCIONES, cwd=src, env=env)
        pre = self.inst / "nod"
        for d in ("lib/cmake/nod", "include"):
            (pre / d).mkdir(parents=True, exist_ok=True)
        shutil.copy(self.obj / "nod/release/libnod.a", pre / "lib")
        shutil.copy(src / "nod-ffi/include/nod.h", pre / "include")
        # Solo la estática: un fichero menos en la release. Las bibliotecas del sistema, como en nodConfig.cmake.in.
        (pre / "lib/cmake/nod/nodConfig.cmake").write_text("""\
get_filename_component(_nod "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
if (NOT TARGET nod::nod)
  add_library(nod::nod_static STATIC IMPORTED)
  set_target_properties(nod::nod_static PROPERTIES IMPORTED_LOCATION "${_nod}/lib/libnod.a"
    INTERFACE_INCLUDE_DIRECTORIES "${_nod}/include" INTERFACE_LINK_LIBRARIES "ntdll;userenv;ws2_32;dbghelp;bcrypt")
  add_library(nod::nod INTERFACE IMPORTED)
  set_target_properties(nod::nod PROPERTIES INTERFACE_LINK_LIBRARIES nod::nod_static)
endif ()
unset(_nod)
""")

    def dawn(self):
        src = self.extrae("dawn.tar.gz", "dawn")
        self.corre(sys.executable, src / "tools/fetch_dawn_dependencies.py", "--directory", src)
        for p in sorted((REPO / "patches/dawn").glob("*.patch")):
            # Dentro de build/, que está dentro del repo: sin el techo, git se saltaría las rutas del parche.
            env = dict(self.env, GIT_CEILING_DIRECTORIES=self.src.as_posix())
            corre("git", "apply", "--whitespace=nowarn", "--ignore-whitespace", p, cwd=src, env=env)
        si = ["DAWN_ENABLE_INSTALL", "DAWN_USE_BUILT_DXC", "DAWN_FORCE_SYSTEM_COMPONENT_LOAD"]
        no = ["DAWN_FETCH_DEPENDENCIES", "DAWN_BUILD_SAMPLES", "DAWN_BUILD_BENCHMARKS", "DAWN_BUILD_TESTS",
              "DAWN_USE_GLFW", "DAWN_USE_WINDOWS_UI", "DAWN_DXC_ENABLE_ASSERTS_IN_NDEBUG", "TINT_BUILD_TESTS",
              "TINT_BUILD_CMD_TOOLS", "TINT_BUILD_IR_BINARY"]
        self.cmake(src, self.obj / "dawn", self.inst / "dawn", "-DDAWN_BUILD_MONOLITHIC_LIBRARY=SHARED",
                   *(f"-D{o}=ON" for o in si), *(f"-D{o}=OFF" for o in no), destinos=("webgpu_dawn", "dxcompiler"))
        # Dawn la carga al usarla: no está entre sus bibliotecas ni la instala.
        shutil.copy(next((self.obj / "dawn").rglob("dxcompiler.dll")), self.inst / "dawn/bin")

    def licencias(self, d):
        """Textos de licencia de lo que va dentro de cada biblioteca, sacados de las mismas fuentes que se compilan."""
        dst, src = self.inst / d / "licencias", self.src / d
        dst.mkdir(exist_ok=True)
        if d == "sdl":
            shutil.copy(src / "LICENSE.txt", dst / "SDL-LICENSE.txt")
            shutil.copy(self.src / "libusb/COPYING", dst / "libusb-COPYING.txt")
        elif d == "dawn":
            tp, dxc = src / "third_party", src / "third_party/directx-shader-compiler/src"
            shutil.copy(src / "LICENSE", dst / "Dawn-LICENSE.txt")
            shutil.copy(dxc / "LICENSE.TXT", dst / "DXC-LICENSE.txt")
            shutil.copy(dxc / "ThirdPartyNotices.txt", dst / "DXC-ThirdPartyNotices.txt")
            shutil.copy(dxc / "lib/DxilCompression/LICENSE.TXT", dst / "DXC-DxilCompression-LICENSE.txt")
            une(dst / "Dawn-dependencias.txt", "Bibliotecas enlazadas en libwebgpu_dawn.dll y dxcompiler.dll.",
                [(f"{n}: {f}", tp / n / f) for n, f in (
                    ("spirv-tools", "src/LICENSE"), ("spirv-headers", "src/LICENSE"), ("vulkan-headers", "src/LICENSE.md"),
                    ("vulkan-utility-libraries", "src/LICENSE.md"), ("abseil-cpp", "LICENSE"),
                    ("directx-headers", "src/LICENSE"), ("renderdoc", "LICENSE.md"))])
        elif d == "nod":
            for f in ("LICENSE-MIT", "LICENSE-APACHE"):
                shutil.copy(src / f, dst / f"nod-{f}.txt")
            arbol = subprocess.run([str(self.out / "cargo/bin/cargo.exe"), "tree", "--locked", "--target",
                                    "x86_64-pc-windows-gnullvm", "-p", "nod-ffi", "--no-default-features", "--features",
                                    NOD_FUNCIONES, "-e", "normal", "--prefix", "none", "--format", "{p}|{l}"],
                                   cwd=src, env=self.env, capture_output=True, text=True, encoding="utf8", check=True).stdout
            crates = sorted({(m[1], m[2], m[3]) for m in re.finditer(r"^(\S+) v(\S+)[^|\n]*\|([^\n]*?)(?: \(\*\))?$", arbol, re.M)
                             if m[1] not in ("nod", "nod-ffi")})
            reg = next((self.out / "cargo/registry/src").iterdir())
            cabeza, textos = ["Bibliotecas de Rust (y de C) enlazadas en nod:", ""], []
            for n, v, lic in crates:
                carpeta = reg / f"{n}-{v}"
                # En la raíz del crate y, en los -sys, en la copia de la biblioteca de C que compilan.
                fs = [f for f in sorted(carpeta.rglob("*")) if f.is_file() and len(f.relative_to(carpeta).parts) <= 3
                      and re.match(r"(?i)(licen[cs]e|copying|notice|copyright|unlicense)", f.name) and f.suffix not in (".rs", ".py")]
                cabeza.append(f"{n:28} {v:16} {lic}" + ("" if fs else "  (el paquete no trae texto)"))
                textos += [(f"{n} {v}: {f.relative_to(carpeta).as_posix()}", f) for f in fs]
            une(dst / "nod-dependencias.txt", "\n".join(cabeza), textos)
            doc = self.out / "rustup/toolchains" / f"{RUST}-x86_64-pc-windows-gnullvm/share/doc/rust"
            shutil.copy(doc / "COPYRIGHT-library.html", dst / "Rust-std-COPYRIGHT.html")

    def comprueba(self):
        """Ningún fichero puede pedir el runtime de Visual C++ ni las DLL de llvm-mingw."""
        malas = ("msvcp", "vcruntime", "concrt", "libc++", "libunwind", "libwinpthread", "dxil.dll")
        for f in sorted(self.inst.rglob("*.dll")):
            r = subprocess.run([str(self.out / "llvm-mingw/bin/llvm-readobj.exe"), "--coff-imports", str(f)],
                               capture_output=True, text=True, check=True)
            pide = [l.split(":", 1)[1].strip() for l in r.stdout.splitlines() if l.strip().startswith("Name:")]
            if [p for p in pide if p.lower().startswith(malas)]:
                sys.exit(f"{f} pide {pide}")
            print(f"{f.relative_to(self.out)}: solo DLL de Windows")


def une(destino, cabeza, textos):
    """Junta textos de licencia en un fichero. Uno repetido se pone una sola vez."""
    vistos = {}
    for quien, f in textos:
        t = f.read_text(encoding="utf8", errors="replace").strip()
        vistos.setdefault(re.sub(r"\s+", " ", t), ([], t))[0].append(quien)
    raya = "=" * 90
    destino.write_text("\n\n".join([cabeza] + ["\n".join([raya, *q, "-" * 90, t]) for q, t in vistos.values()]) + "\n",
                       encoding="utf8", newline="\n")


def borra(d):
    def suelta(f, ruta, _):  # los objetos de git son de solo lectura
        os.chmod(ruta, 0o700)
        f(ruta)
    shutil.rmtree(d, onexc=suelta)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--salida", type=Path, default=REPO / "build/win-deps")
    p.add_argument("-j", type=int, default=os.cpu_count(), dest="hilos")
    p.add_argument("--solo", default="sdl,nod,dawn")
    a = p.parse_args()
    t = Trabajo(a.salida.resolve(), a.hilos)
    t.toolchain()
    for d in a.solo.split(","):
        if (t.inst / d / "hecho").exists():
            print(f"{d}: ya está")
        else:
            getattr(t, d)()
            (t.inst / d / "hecho").touch()
        if not (t.inst / d / "licencias").exists():
            t.licencias(d)
    t.comprueba()


if __name__ == "__main__":
    main()

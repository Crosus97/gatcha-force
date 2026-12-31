#!/usr/bin/env python3
"""Descarga el toolchain de tools/deps.json en build/deps y lo extrae.

Solo para el desarrollador que monta la release: el jugador nunca ejecuta esto,
la release ya lleva el toolchain recortado.

  tools/fetch-toolchain.py [--deps build/deps] [--plataforma linux|windows]

Cada fichero se comprueba por tamaño y sha256 (y sha1 si deps.json lo da).
Resultado en <deps>/toolchain/{bin,lib/clang,sysroot/usr/include}. El de Windows, ya recortado, en
<deps>/toolchain-windows, y se puede montar desde los dos sistemas.
"""
import argparse
import hashlib
import io
import json
import shutil
import subprocess
import sys
import tarfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def download(entry, downloads: Path) -> Path:
    name = entry["url"].rsplit("/", 1)[1].replace("%2B", "+")
    path = downloads / name
    downloads.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.stat().st_size != entry["size"]:
        print(f"descargando {entry['url']}", flush=True)
        subprocess.run(["curl", "-fL", "-C", "-", "--retry", "3", "-o", str(path), entry["url"]],
                       check=True)
    size = path.stat().st_size
    if size != entry["size"]:
        sys.exit(f"{name}: tamaño {size}, se esperaba {entry['size']}")
    sums = {"sha256": hashlib.sha256(), "sha1": hashlib.sha1()}
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            for h in sums.values():
                h.update(block)
    for algo, h in sums.items():
        want = entry.get(algo)
        got = h.hexdigest()
        if want and got != want:
            sys.exit(f"{name}: {algo} {got}, se esperaba {want}")
        print(f"{name}: {algo} {got}" + (" OK" if want else " (no fijado en deps.json)"))
    return path


def wanted(name: str, members) -> bool:
    return any(name == m or (m.endswith("/") and name.startswith(m)) for m in members)


def extract_tar(fileobj, members, dest: Path, strip=""):
    with tarfile.open(fileobj=fileobj, mode="r|*") as tar:
        for info in tar:
            name = info.name.lstrip("./")
            if strip and name.startswith(strip):
                name = name[len(strip):]
            if not wanted(name, members) or info.isdir():
                continue
            target = dest / name
            target.parent.mkdir(parents=True, exist_ok=True)
            if target.is_symlink() or target.exists():
                target.unlink()
            if info.issym():
                target.symlink_to(info.linkname)
            elif info.isfile():
                with tar.extractfile(info) as src, target.open("wb") as out:
                    shutil.copyfileobj(src, out)
                target.chmod(info.mode & 0o777)


def deb_data(path: Path):
    """Devuelve el data.tar.* de un .deb (formato ar) como fichero en memoria."""
    blob = path.read_bytes()
    assert blob[:8] == b"!<arch>\n", "no es un .deb"
    off = 8
    while off < len(blob):
        header = blob[off : off + 60]
        name = header[:16].decode().strip().rstrip("/")
        size = int(header[48:58].decode().strip())
        if name.startswith("data.tar"):
            return io.BytesIO(blob[off + 60 : off + 60 + size])
        off += 60 + size + (size & 1)
    sys.exit(f"{path}: sin data.tar")


def license_text(lic) -> bytes:
    blob = subprocess.run(["curl", "-fsSL", lic["url"]], check=True, capture_output=True).stdout
    if hashlib.sha256(blob).hexdigest() != lic["sha256"]:
        sys.exit(f"licencia: sha256 no coincide: {lic['url']}")
    return blob


def fetch_windows(deps, base: Path):
    downloads, out = base / "downloads", base / "toolchain-windows"
    tmp = base / "toolchain-windows.tmp"  # se cambia de nombre al final: a medias no vale
    shutil.rmtree(tmp, ignore_errors=True)
    entry = deps["windows"]["llvm_mingw"]
    files = {name: name for name in (ROOT / "tools/toolchain-windows.txt").read_text().split()}
    files.update({name: "licenses/" + to for name, to in entry["licenses"].items()})
    with zipfile.ZipFile(download(entry, downloads)) as z:
        for name, to in files.items():
            (tmp / to).parent.mkdir(parents=True, exist_ok=True)
            (tmp / to).write_bytes(z.read(entry["strip_prefix"] + name))  # KeyError si falta alguno
    ninja = deps["windows"]["ninja"]
    with zipfile.ZipFile(download(ninja, downloads)) as z:
        for m in ninja["members"]:
            (tmp / "bin" / m).write_bytes(z.read(m))
    (tmp / "licenses/ninja.txt").write_bytes(license_text(deps["ninja"]["license"]))
    shutil.rmtree(out, ignore_errors=True)
    tmp.rename(out)
    print(f"toolchain en {out}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--deps", default=str(ROOT / "build/deps"))
    ap.add_argument("--plataforma", choices=("linux", "windows"), default="linux")
    args = ap.parse_args()
    deps = json.loads((ROOT / "tools/deps.json").read_text(encoding="utf-8"))
    base = Path(args.deps)
    if args.plataforma == "windows":
        return fetch_windows(deps, base)
    downloads = base / "downloads"
    out = base / "toolchain"

    llvm = deps["llvm"]
    llvm_archive = download(llvm, downloads)
    if not (out / "bin" / "clang").exists():
        with llvm_archive.open("rb") as f:
            print("extrayendo LLVM (lee el .tar.xz entero)", flush=True)
            extract_tar(f, llvm["members"], out, llvm.get("strip_prefix", ""))

    # Licencias fijadas por hash: <deps>/toolchain/licenses/<pieza>.txt
    (out / "licenses").mkdir(parents=True, exist_ok=True)
    for name in ("llvm", "ninja"):
        lic = deps[name]["license"]
        (out / "licenses" / f"{name}.txt").write_bytes(license_text(lic))

    ninja = deps["ninja"]
    with zipfile.ZipFile(download(ninja, downloads)) as z:
        (out / "bin").mkdir(parents=True, exist_ok=True)
        for m in ninja["members"]:
            (out / "bin" / m).write_bytes(z.read(m))
            (out / "bin" / m).chmod(0o755)

    libc = deps["libc6_dev"]
    extract_tar(deb_data(download(libc, downloads)), libc["members"], out / "sysroot")

    print(f"toolchain en {out}")


if __name__ == "__main__":
    main()

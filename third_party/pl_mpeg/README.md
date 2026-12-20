# pl_mpeg

Decodificador de MPEG-1 (vídeo), MP2 y demultiplexor MPEG-PS en un solo fichero C.

| Campo | Valor |
|---|---|
| Origen | https://github.com/phoboslab/pl_mpeg |
| Commit | `c871f2be022ece7ef4f64230b4fb8e1fb9eb6023` (30-12-2025) |
| `pl_mpeg.h` sha256 | `3a8cb30c83c2a1147719c30fe0c8b93da2987aa43140077c575b39aaa75fc2c9` |
| Licencia | MIT |

`pl_mpeg.h` está sin modificar. La licencia sale de su línea 3 (`SPDX-License-Identifier: MIT`)
y del README del upstream ("Single-file MIT licensed library"). El upstream no trae el texto de
la licencia, así que `LICENSE` es el texto MIT estándar con el autor que nombra la cabecera.

Uso en Gatcha Force: de momento solo en herramientas de desarrollo (`tools/sofdec`), para
analizar los vídeos Sofdec de la ISO del jugador. No va en la release. El vídeo de CRI necesita
los parches de `patches/pl_mpeg/`: `0001-intra-dc-precision.patch` (DC intra de 11 bits) y
`0002-sequence-header-matrices.patch` (cabeceras de secuencia repetidas). Ver
`docs/ANALISIS.md`, "Vídeos Sofdec".

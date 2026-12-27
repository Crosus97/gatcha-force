# Textos de licencia descargados

Textos de licencia de componentes cuyo paquete precompilado no los trae. Están copiados sin
cambios de su repositorio original, en la versión que usa el proyecto. `make release` los copia a
`licenses/` de la release.

`nod-dependencias.txt` y `Dawn-dependencias.txt` son los textos de las bibliotecas que esos dos paquetes
llevan enlazadas. Los genera `tools/licencias.py` (ahí está de dónde sale cada uno).

| Fichero | Componente | Origen | sha256 |
|---|---|---|---|
| `Dawn-LICENSE.txt` | Dawn | `https://raw.githubusercontent.com/google/dawn/d6b3caf659377610c66a1a99168e6789658c7dc7/LICENSE` | `0493f897193af1796d5054659f45ec7d4c5af648fa67a99f01d30e55cc805abc` |
| `nod-LICENSE-MIT.txt` | nod | `https://raw.githubusercontent.com/encounter/nod/ebd80cac99b48a323200d84365e07a58cc27412d/LICENSE-MIT` | `544ffe9befaefa6b59ab1fdde58789069ba7c1b65432bdea273a16b2117909b7` |
| `DroidSans-LICENSE.txt` | Droid Sans | `https://raw.githubusercontent.com/google/fonts/bfd28d000f58ed495f01bf5a3c07197413ea84bf/apache/droidsans/LICENSE.txt` | `cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30` |
| `nod-LICENSE-APACHE.txt` | nod | `https://raw.githubusercontent.com/encounter/nod/ebd80cac99b48a323200d84365e07a58cc27412d/LICENSE-APACHE` | `fd363f1eb5135402a2e66f4a6173e6eff06daabe79d150acd7c669d33b985b4e` |

Versiones:
- **Dawn:** aurora usa el paquete `v20260807.225922` de `encounter/dawn` (bifurcación de
  `google/dawn`). Su release dice "Built from latest `main` at `1155e0ed…`"; ese commit es un merge
  de encounter cuyo padre en `google/dawn` es `d6b3caf6` (`gh api repos/google/dawn/compare/d6b3caf…...main`
  da `behind_by=0`). El `LICENSE` de `encounter/dawn` en `1155e0ed` es idéntico byte a byte (`cmp`).
  El fichero da BSD-3-Clause a todo Dawn y Apache-2.0 solo a `generator/templates/art/*` y
  `tools/android/webgpu/*` (Android), que no van en el binario.
- **nod:** paquete `v2.0.0-alpha.12`; la etiqueta apunta al commit `ebd80cac`. `encounter/nod` es
  el repositorio original (no es una bifurcación). Licencia MIT OR Apache-2.0, a elección.

Para volver a descargarlos y comprobarlos:

```
curl -fsSL -o Dawn-LICENSE.txt https://raw.githubusercontent.com/google/dawn/d6b3caf659377610c66a1a99168e6789658c7dc7/LICENSE
curl -fsSL -o nod-LICENSE-MIT.txt https://raw.githubusercontent.com/encounter/nod/ebd80cac99b48a323200d84365e07a58cc27412d/LICENSE-MIT
curl -fsSL -o nod-LICENSE-APACHE.txt https://raw.githubusercontent.com/encounter/nod/ebd80cac99b48a323200d84365e07a58cc27412d/LICENSE-APACHE
curl -fsSL -o DroidSans-LICENSE.txt https://raw.githubusercontent.com/google/fonts/bfd28d000f58ed495f01bf5a3c07197413ea84bf/apache/droidsans/LICENSE.txt
sha256sum *.txt
```

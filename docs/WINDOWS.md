# Versión para Windows (#19): plan para la 0.4.0

**Estado: aprobado el 31-12-2026, con las decisiones del apartado 10. Tarea 1 hecha.** Rama: `feat/windows`, sacada de `feat/menu-tv` (`ca334df`).

Los apartados 1 a 9 son el plan; lo que ha salido al hacerlo está en el 11.

Lo marcado como **medido** o **probado** se hizo el 31-12-2026 en el portátil (i7-12800H, 16 GB, NVIDIA T600, Windows 11 compilación 26300), en una
carpeta temporal y sin cambiar el repo. El runtime de esas pruebas es el de `3c2e3cb` compilado con clang-cl. «Guía» es la documentación oficial de
RecompLauncher: [DEVELOPERS.md](https://github.com/elripalda/RecompLauncher/blob/d2c9f9d65a3acfac4fd6412dd8961c21e029bffe/docs/DEVELOPERS.md), commit `d2c9f9d6`.

## Resumen

- **Es viable.** Con llvm-mingw, el C generado compila sin cambios. El juego funciona con esa DLL, con D3D12 y con Vulkan.
- **Compilador:** llvm-mingw recortado, 54 MB dentro del `.zip`. El `.zip` entero rondará los 77 MB; el `.tar.xz` de Linux ocupa 110.
- **Tiempo de `prepare`:** unos 3 min y 20 s en el portátil; 4 min y 28 s limitado a 4 núcleos.
- **Tres problemas que no estaban previstos:**
  1. Nuestros programas y las DLL de Dawn, SDL3 y nod necesitan el runtime de Visual C++, que no es software libre. `dxil.dll` tampoco lo es.
  2. Smart App Control, de Windows 11, puede impedir el juego aunque firmemos: el módulo se compila en cada PC y nunca estará firmado.
  3. Una ISO en una carpeta con eñe o tilde no se abre. El arreglo está probado.

Las decisiones están en el apartado 10.

## 1. Compilador para `prepare`

**Propuesta: [llvm-mingw 20261006](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261006), variante UCRT x86_64.** Lleva LLVM 23.1.3, la misma versión
que la release de Linux. Hay versiones más nuevas (20261215, con LLVM 23.1.8), pero conviene subir las dos plataformas a la vez.

| Qué | Dato |
|---|---|
| Paquete original | 190.836.485 bytes, SHA-256 `317492c456aa27ee607a5919f1d2d38dcdc1112516a24d0bf4b00d078f52d17a`; 737 MB extraído |
| Recortado, con ninja 1.13.2 | 138 MB en disco, **53,7 MB en `.zip`** |
| Qué se queda | `clang-23.exe`, `ld.lld.exe`, 5 DLL suyas, `ninja.exe`, las 151 cabeceras que abre la compilación y 13 ficheros para enlazar |

**Licencias** (textos dentro del propio paquete):

| Parte | Licencia |
|---|---|
| clang, lld, libc++, libunwind, compiler-rt | Apache-2.0 con excepción de LLVM |
| Cabeceras y bibliotecas de mingw-w64 | ZPL 2.1, con partes de dominio público, BSD o LGPL; el texto dice que es compatible con la GPL |
| `libwinpthread-1.dll` | MIT, con partes de tipo BSD (`COPYING.winpthreads.txt`) |
| ninja | Apache-2.0 |

**Qué se ha probado:**
- Los 351 ficheros (172 trozos, sus 172 copias de reserva y los 7 de `module/`) compilan y enlazan **sin cambiar ni el código generado ni los
  submódulos**. Se usan las mismas opciones que en `runtime/launcher/main.cpp`, menos `-fPIC`, y con `-target x86_64-w64-mingw32`.
- Al revés que en Linux, la DLL no puede dejar símbolos pendientes: se enlaza con UCRT. Solo pide UCRT y `KERNEL32.dll`, que vienen con Windows 10 y 11.
- La DLL ocupa 112,6 MB. Al cargarla, el tamaño y la huella del DOL son los esperados.
- **En el juego:** el runtime de siempre, reenlazado contra ella, llega al combate de la demo (5.380 fotogramas, D3D12). El trabajo por fotograma es de
  5,28 ms, frente a 5,33 ms con el módulo de clang-cl: una pasada de cada uno.

**Qué no está probado:** que el resultado sea igual bit a bit. El sonido de las dos pasadas no coincide, pero la demo sigue el reloj real y no se comprobó si
dos pasadas del mismo ejecutable coinciden. Lo dirá `tools/verifica` (tarea 4).

**Aurora y Dawn no se compilan en el PC del jugador:** van ya compilados en la release. Compilan en Windows con MSVC y clang-cl, también en CI
(`.github/workflows/runtime.yml`). Con llvm-mingw no se ha probado y no hace falta: el módulo y el runtime solo se hablan por funciones de C.

**Descartados:** el LLVM oficial para Windows (901 MB en `.tar.xz`) usa el destino MSVC, que necesita las cabeceras y bibliotecas de Visual Studio y del SDK.
El CLANG64 de MSYS2, que propone la #19, no se ha probado: llvm-mingw ya cumple y viene en un solo fichero con huella fija.

## 2. Lo que no es libre: runtime de Visual C++ y `dxil.dll`

**Resuelto en la tarea 1:** todo compila con llvm-mingw y no se usa ninguna de estas opciones (apartado 11). Se deja el estudio original.

`CLAUDE.md` solo admite en la release herramientas propias o con licencia libre. Hoy el build de Windows no lo cumple:

- **Runtime de Visual C++.** `gatcha-runtime.exe` pide `MSVCP140.dll`, `MSVCP140_ATOMIC_WAIT.dll` y `VCRUNTIME140*.dll`. `webgpu_dawn.dll`, `dxcompiler.dll`, `SDL3.dll`
  y `nod.dll`, que aurora descarga ya compiladas, también piden parte de ellas (`llvm-readobj --coff-imports`). Windows no las garantiza, y repartirlas tiene
  [condiciones de Microsoft](https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files).
- **`dxil.dll`** va firmada por Microsoft, y el paquete de DXC trae para sus binarios `LICENSE-MS.txt`: exige indemnizar a Microsoft y prohíbe pasarla a una
  licencia que obligue a dar el código. Es difícil de casar con la GPL.

**`dxil.dll` se puede quitar.** Desde la 1.8.2502, DXC [firma los shaders sin ella](https://github.com/microsoft/DirectXShaderCompiler/releases/tag/v1.8.2502), pero Dawn se
niega a arrancar D3D12 si no encuentra un fichero con ese nombre. Probado:

| `dxil.dll` | Resultado |
|---|---|
| Quitada | D3D12 falla (`DynamicLib.Open: dxil.dll`), aurora pasa sola a Vulkan y el juego funciona |
| Una DLL propia y vacía, de 7,7 KB | D3D12 funciona igual, con los shaders compilados desde cero |

**Runtime de Visual C++, opciones:**

| Opción | A favor | En contra |
|---|---|---|
| **A. Compilar Dawn, DXC, SDL3 y nod desde sus fuentes, con el runtime enlazado dentro** (recomendada) | El jugador no instala nada, y no va ninguna DLL de Microsoft. Permite quitar en Dawn la exigencia de `dxil.dll` | Primera compilación larga. aurora lo contempla (`AURORA_DAWN_PROVIDER=vendor`), pero no está probado. Dentro queda código del runtime de Microsoft, como en cualquier programa hecho con Visual Studio |
| B. Pedir al jugador el paquete de Visual C++ | Nada que compilar. Muchos PC ya lo tienen | Es un instalador, y la guía pide «No admin rights, no installer» |
| C. Meter sus DLL en el `.zip` | Lo más fácil | Rompe la regla del proyecto y cierra la firma gratuita (apartado 7) |

## 3. Tiempo de `prepare`

Proceso completo: sacar el DOL, traducir, compilar y enlazar, con Defender activo y enchufado.

| Equipo | Hilos | Tiempo |
|---|---|---|
| i7-12800H, primera pasada (toolchain entero, 2,5 GB de RAM libres) | 20 | 203,6 s |
| i7-12800H, segunda pasada (toolchain recortado) | 20 | 192,0 s |
| i7-12800H limitado a 4 núcleos P | 8 | 267,7 s |
| i7-12800H limitado a 4 núcleos E, los de bajo consumo | 4 | **unos 9 min y medio, estimado** |
| Steam Deck, como referencia (0.3.0, Linux) | 8 | 458 s |

- Casi todo es compilar: sacar el DOL y traducir suman menos de 1 s.
- **La estimación:** 44 de los 351 ficheros tardan 34,0 s en los 4 núcleos P y 71,3 s en los 4 E; se aplica esa proporción a los 267,7 s.
- **PC más modestos:** los núcleos limitados siguen siendo de 2022 y comparten la memoria del portátil. Un PC antiguo de verdad no se ha medido y puede tardar más.
  RecompLauncher no pone límite de tiempo; solo corta si no se escribe nada en una hora (guía, «prepare»).
- **Memoria:** cada compilador llegó a 281 MB en las muestras, y los 20 juntos, a 2,6 GB. En un PC con 8 GB y muchos hilos conviene limitar los trabajos según
  la RAM libre.
- **Disco:** al terminar de compilar, antes de borrar nada, ocupa 625 MB. RecompLauncher no empieza si queda menos de 1 GB libre, así que cabe; las texturas HD van aparte.

## 4. Gráficos

- **D3D12, principal.** aurora prueba D3D12, Vulkan y D3D11, en ese orden, y pasa al siguiente si uno no arranca (`lib/aurora/lib/aurora.cpp`). El paso a Vulkan está probado.
- **Falta poder elegir:** el runtime no tiene opción para forzar Vulkan. Propuesta: `--graficos auto|d3d12|vulkan`, un ajuste en `ajustes.ini` y otro en la ficha, solo en Windows.
- **D3D11 no se ofrece:** [Dawn lo da por no preparado](https://github.com/encounter/dawn/blob/1155e0ed531126f33a1279afa029349651ca1c93/docs/support.md). Si el juego acaba en él, debe avisar.

**Requisitos propuestos.** Los de gráficos salen de ese mismo documento de Dawn:

| | Mínimo |
|---|---|
| Windows | 10 versión 1903 (18362) o posterior, y 11; x64. Lo fija el manifiesto UTF-8 (apartado 6) |
| D3D12 | Nivel 11_1, u 11_0 con Resource Binding Tier 2 |
| Vulkan, alternativa | 1.1 |

**Probado en la NVIDIA T600 y en la Intel UHD del portátil** (apartado 17). Falta AMD. Windows 10 tampoco está probado. Hasta entonces, la ficha no debe prometer GPU concretas.

## 5. Mando, vibración, sonido y botones

El código es el mismo que en Linux: SDL3 3.4.20 para mando, vibración y sonido, y la reasignación guarda en `config/input.json`.

| Qué | Estado en Windows |
|---|---|
| Teclado y mando virtual | Probado |
| Reasignar botones | Probado con mando virtual y teclado (`docs/MENU-AJUSTES.md`, fase 5) |
| Sonido | WASAPI, probado; confirmado de oído por el usuario |
| Mando de Xbox u otro de verdad, y su vibración | **Sin probar.** Necesita tus manos |
| Gatillos como botón nuevo, ratón | Sin probar |

La guía pide no leer el mando con la ventana en segundo plano: ya es así, porque aurora solo lo activa si se le pide y no se le pide.

## 6. Partidas, rutas y registros

Todo va en `{data}`, igual que en la Deck: `user/GC` (partidas `.gci`), `config`, `cache`, `texturas-hd`, `logs` (una carpeta por sesión) y `build`. La guía prohíbe
escribir en `%APPDATA%`; sin `--data`, el runtime sí lo usa, pero eso solo pasa en desarrollo. Los `.gci` valen entre Windows y la Deck sin convertirlos.

**Caracteres en las rutas (probado):**

| Programa | `Ñandú` | `Łódź 日本` |
|---|---|---|
| `gatcha-dol`, hoy | **Falla** (`invalid UTF-8 in path`) | **Falla** |
| `dolrecomp`, hoy | Bien | **Falla** |
| Los dos con un manifiesto `activeCodePage=UTF-8` | Bien | Bien |
| clang y ninja | Bien | Bien |

El manifiesto se añade al compilar, sin parches. Hay que ponerlo en todos nuestros programas. También se revisará el límite de 260 caracteres.

**Informes de fallo:** en Windows solo dicen «Windows», sin versión, y no llevan la pila (`runtime/src/crash.cpp`). Hay que completarlos y guardar los `.pdb` de cada versión.

## 7. SmartScreen, Smart App Control y antivirus

**SmartScreen.** Sin firma, avisa («Windows protected your PC») y hay que pulsar «Run anyway». La reputación empieza de cero en cada versión. Con certificado de pago
también avisa al principio, y los EV ya no se libran ([Microsoft](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/smartscreen-reputation)). No se ha
comprobado si el aviso sale al instalar con RecompLauncher.

**Smart App Control (Windows 11). El riesgo más serio.** Según esa misma página, bloquea cualquier ejecutable sin firmar y sin buena reputación, venga o no de
Internet. Nuestro módulo es una DLL distinta en cada PC: **firmar la release no lo arregla**, y
[no hay excepciones por programa](https://learn.microsoft.com/en-us/answers/questions/6086325/smart-app-control-blocks-locally-compiled-net-dlls) (foro de Microsoft, fuente
secundaria). En el portátil está apagado, así que no se ha podido reproducir. Propuesta: que `prepare` cargue la DLL al terminar y, si Windows la bloquea, lo
explique; y decirlo en el README y en la ficha.

**Antivirus.**
- RecompLauncher pasa cada release por VirusTotal, y lo que marcan varios motores se queda retenido hasta que lo revisan a mano
  ([SECURITY.md](https://github.com/elripalda/RecompLauncher/blob/d2c9f9d65a3acfac4fd6412dd8961c21e029bffe/SECURITY.md)). El límite de 3 no sale en su documentación pública: es el que consta en `docs/PUBLICAR.md`.
- Hay precedentes: Defender marcó [un programa de llvm-mingw](https://github.com/mstorsjo/llvm-mingw/issues) (#406, `llvm-size.exe`) y ESET puso en cuarentena
  [el `clang-18.exe` de Windhawk](https://forum.eset.com/topic/41856-false-positive-windhawk-file-clang-18exe).
- En las pruebas, el Defender del portátil no bloqueó nada. Un paquete de prueba completo (77 MB en `.zip`, con el compilador) da «found no threats» en su análisis a mano. Es un motor de más de 70: **no sabemos qué dirá VirusTotal**.

| Opción | Qué aporta |
|---|---|
| **Escanear pronto** (recomendada) | Un `.zip` de prueba a VirusTotal, desde tu cuenta, en cuanto exista: antes de pulir nada. Subirlo lo hace accesible a terceros |
| **Binarios de LLVM y ninja sin tocar** (recomendada) | Ni quitar símbolos ni comprimir: conservan la huella de los oficiales |
| **Compilar la release en CI** (recomendada) | La guía lo pide, y se puede comprobar de dónde sale cada fichero |
| Reclamar a cada antivirus | Lo que [indica VirusTotal](https://docs.virustotal.com/docs/false-positive). Lleva tiempo y hay que repetirlo |
| Firma gratuita de [SignPath Foundation](https://signpath.org/terms.html) | Para proyectos libres ya publicados y sin componentes propietarios. Para más adelante |
| Firma de pago | Entre 150 y 300 $ al año. La de Azure, para particulares, [solo en EE. UU. y Canadá](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/code-signing-options) |
| Descargar el compilador durante `prepare` | Descartada: la guía pide que todo vaya en el fichero de la release |

## 8. Qué pide RecompLauncher

| Requisito (guía) | Qué haremos |
|---|---|
| Un fichero por sistema, con sistema y procesador en el nombre, en `.zip` o `.7z` | `GatchaForce-0.4.0-Windows-x64.zip`, en la misma release que el de Linux |
| `recomplauncher.json` arriba del `.zip` | El mismo fichero para los dos sistemas |
| `program`: el primero hecho para el sistema del jugador | `["gatcha-force.exe", "gatcha-force"]` en `start` y en `prepare` |
| `prepare` sin ventana, con `progress` y errores en UTF-8, y el motivo al final | Ya es así en Linux. Los argumentos y `done` no cambian |
| Escribir solo en `{install}` y `{data}`; sin instalador ni permisos de administrador | Apartados 2 y 6 |
| `system.windows` | `{"version": "10.0.18362", "graphics": {"d3d12": "11_1"}}`. El nivel de D3D12 se enseña, pero no se comprueba |
| No distribuir la carpeta `recompdata` | Se comprueba al montar el paquete |

## 9. Qué hay y qué falta

**Hecho:** el runtime, `gatcha-dol`, `gatcha-texturas` y `dolrecomp` compilan y funcionan en Windows. `tools/win/build.ps1` compila con MSVC o clang-cl. El icono va dentro del
ejecutable. La CI compila en los dos sistemas. El módulo se compila con llvm-mingw.

**Tareas, en orden.** Cada commit compila también en Linux. Las cuatro primeras quitan los riesgos grandes; si alguna falla, se para y se replantea.

- [x] 1. **Dependencias sin runtime de Visual C++ ni `dxil.dll`**, con llvm-mingw y parches en `patches/`. Ningún fichero pide `MSVCP140` ni `VCRUNTIME140` (apartado 11).
      Incluye el manifiesto UTF-8 y la comparación de imágenes.
- [x] 2. **Módulo como DLL:** `GATCHA_RELEASE` en Windows, `module_loader.cpp` con `LoadLibraryExW` y exportaciones en `gg4e08_module.h` (apartado 12).
- [x] 3. **Toolchain:** entrada de Windows en `tools/deps.json`, `fetch-toolchain.py --plataforma windows` y su lista, `tools/toolchain-windows.txt` (apartado 13).
- [x] 4. **`gatcha-force.exe`** (apartado 14):
  - [x] lanzar procesos, buscar su carpeta, idioma y altura de la pantalla sin Linux, y `build.ninja` sin `sh`;
  - [x] el manifiesto UTF-8 también en `gatcha-force.exe` (los demás ya lo llevan);
  - [x] trabajos según la RAM, y aviso de Smart App Control (texto y fuentes, en el apartado 11);
  - [x] comparar con `tools/verifica` el módulo de llvm-mingw y el de Linux.
- [x] 5. **Paquete** (apartado 15):
  - [x] `tools/win/release.py`, `packaging/THIRD-PARTY-Windows.md` y licencias; comprobado que no lleva nada del juego;
  - [x] un `.zip` de prueba, comprobado en el portátil. Se publicó como pre-release `v0.4.0-prueba.1` y se borró el 1-1-2027: en GitHub solo van versiones terminadas (`docs/PUBLICAR.md`);
  - [x] **primer escaneo:** 0 de 65 motores detectan algo en `0.4.0-prueba.3` (2-1-2027).
- [x] 6. **Jugar** (apartado 16):
  - [x] sin ventana de consola, opción de gráficos, informes de fallo con la pila y símbolos guardados de cada versión;
  - [x] **borde inferior en D3D12:** la última fila ya no sale negra;
  - [x] **aviso al arrancar** de que la versión de Windows está en desarrollo, en diez idiomas;
  - [ ] que alguien nativo revise las traducciones del aviso: japonés, francés, alemán, italiano, portugués de Brasil, chino simplificado, coreano y ruso (`runtime/src/notice.cpp`);
  - [x] registros e informes en `logs/FECHA_HORA`, una carpeta por sesión, sin el nombre de usuario en las rutas.
- [x] 7. **`recomplauncher.json`, README y ficha:**
  - [x] README y ficha con Windows y el aviso de Smart App Control, y el manifiesto validado con el esquema oficial;
  - [x] prueba con «Add a build» de RecompLauncher: el 2-1-2027 el usuario confirma que se prepara bien y sin problemas.
- [x] 8. **CI** que monta el `.zip` con llvm-mingw, sin la ISO ni subir artefactos (apartado 15).
- [ ] 9. **Pruebas** (apartado 17):
  - [x] en el portátil: rutas largas, texturas HD y actualizar de una versión a otra;
  - [x] gráfica Intel UHD del portátil;
  - [ ] sin equipos para probarlo, lo dicen las notas de la 0.4.0: mando de Xbox con vibración, AMD, Windows 10 y un PC sin Visual Studio;
  - [x] la Deck, con el paquete final de la 0.4.0 (`docs/ROADMAP.md`);
  - [ ] cierre lento: los dos primeros cierres tras actualizar tardaron más de 10 s, con el registro ya terminado y otra compilación en marcha a la vez. Después, entre 0,2 y 2,4 s. Causa sin demostrar;
  - [ ] un bloqueo sin aclarar: el 1-1-2027, con cuatro copias del juego abiertas a la vez y una a pantalla completa con D3D12, esa dejó de responder unos dos minutos y se recuperó sola. No se ha repetido en diez arranques más a pantalla completa;
  - [x] **Imagen de Windows contra la de la Deck con su GPU real** (Vulkan, RADV), con los mismos fotogramas (apartado 14).
- [ ] 10. **Publicar la 0.4.0** (`docs/PUBLICAR.md`), con tu permiso.

`runtime/launcher/main.cpp` no entra en la huella que decide si hay que recompilar, pero `gatcha-dol` y `dolrecomp` sí. Si cambian en Linux, la Deck recompilará al actualizar: se
comprobará y se dirá en las notas.

## 10. Decisiones (31-12-2026)

1. **Sin código de Microsoft en la release:** se prueba primero a compilar Dawn, SDL3 y nod con llvm-mingw. Ha funcionado.
2. **Smart App Control:** se acepta que con él activado quizá no se pueda jugar, pero el bloqueo no puede ser silencioso: `prepare` o el juego lo detectan y lo explican, y va en el README.
3. **Mínimo:** Windows 10 versión 1903 y Windows 11, solo x64.
4. **VirusTotal:** lo sube el usuario en la tarea 5, con el fichero y su SHA-256.

## 11. Resultados de la tarea 1

### Dependencias con llvm-mingw

`tools\win\build.ps1 -Compiler llvm-mingw` lo hace todo. La primera vez llama a `tools/win/dependencias.py`, que descarga las fuentes con huella fija, aplica los
parches, compila y comprueba que ninguna DLL pide `MSVCP`, `VCRUNTIME`, libc++ ni `dxil.dll`. Probado desde cero.

| Pieza | Cambios |
|---|---|
| nod | Ninguno. Se compila con Rust 1.101.0 para `x86_64-pc-windows-gnullvm` |
| SDL3 3.4.20, con libusb 1.0.29 | Ninguno |
| Dawn | `patches/dawn/0001`: unas 20 líneas en 8 ficheros |
| DXC, que compila los shaders de D3D12 | `patches/dawn/0002`: 11 ficheros y una cabecera nueva. `0003`: Dawn deja de exigir `dxil.dll` |
| aurora | `patches/aurora/0004`: `comsuppw.lib`, solo con MSVC |

libc++, libunwind y winpthread van dentro de cada programa. De Visual Studio solo se usan `cmake` y `ninja`, para compilar la release.

**Rendimiento**, con el mismo guion y semilla hasta el combate (5400 fotogramas, una pasada de cada uno, T600):

| Build | Trabajo por fotograma | Espera total por 207 shaders, sin caché | La más larga |
|---|---|---|---|
| clang-cl, D3D12 (el de antes) | 5,25 ms | 3,5 s | 0,9 s |
| llvm-mingw, D3D12 con DXC | 4,96 ms | 4,2 s | 1,2 s |
| llvm-mingw, D3D12 con el FXC de Windows | 4,78 ms | 8,3 s | 2,0 s |
| llvm-mingw, Vulkan | 4,82 ms | 0,7 s | 0,2 s |

DXC se queda: sin él, D3D12 espera el doble. La cifra de Vulkan puede estar ayudada por la caché del driver.

### Imagen

Diez fotogramas de la demo a 1280x960 (4700 a 4704 y 5100 a 5104), con `tools/win/captura.ps1`. La demo sigue el reloj real, así que cada pasada puede ir desplazada algún
fotograma: se compara cada captura con la más parecida, y las que no tienen pareja en la otra ráfaga no cuentan.

| Comparación | Resultado |
|---|---|
| D3D12: llvm-mingw y el build de antes (clang-cl), T600 | 9 de 10 idénticas. La otra solo cambia en el rótulo «Preparando gráficos», que depende de los shaders pendientes |
| D3D12 y Vulkan, T600 | Diferencia máxima de 1 sobre 255, en 59 píxeles como mucho |
| Linux (WSL, Vulkan por software) y Windows (T600), D3D12 o Vulkan | **La misma imagen a la vista**, pero no idéntica: media de 0,13 sobre 255. En las tres revisadas píxel a píxel, el 99,6 % de los píxeles difiere en 1 o nada, y entre 8 y 22 píxeles de 1,2 millones difieren en más de 8 |

**Pendiente (tarea 9):** comparar con la GPU de la Deck, que no es dibujado por software.

Las diferencias con Linux son puntos sueltos en bordes y texturas lejanas, lo esperable entre una GPU y un dibujado por software (llvmpipe).
Para usar llvmpipe hubo que quitar, solo en la copia de pruebas, el filtro de aurora que descarta los dibujados por software.

### Rutas con eñes, tildes y otros alfabetos

El manifiesto `packaging/gatcha-force.manifest` va en `gatcha-runtime`, `gatcha-dol`, `gatcha-texturas` y `dolrecomp` (`runtime/cmake/Manifiesto.cmake`). Probado
con los programas, la ISO, los datos y el registro dentro de `Ñandú año` y de `Łódź 日本`, y la ISO con el nombre `Gotcha ñ.iso`: los tres programas de `prepare` terminan bien, y el juego
arranca, presenta 900 fotogramas y escribe caché, ajustes y registros. Rutas de más de 260 caracteres: el manifiesto las admite, pero Windows también exige tenerlas activadas; sin probar.

### Smart App Control: qué se puede decir

Fuentes oficiales, consultadas el 31-12-2026:

| Punto | Qué dice Microsoft |
|---|---|
| Volver a activarlo sin reinstalar | **Sí**, según las [preguntas frecuentes](https://support.microsoft.com/en-us/windows/smart-app-control-frequently-asked-questions-285ea03d-fa88-4d56-882e-6698afdb7003): «Recent Windows updates allow Smart App Control to be re‑enabled without requiring a clean installation». Quedan excepciones que piden restablecer el PC: el modo S y los diagnósticos opcionales apagados |
| Lo contradice | La [guía para desarrolladores](https://learn.microsoft.com/en-us/windows/apps/develop/smart-app-control/test-your-app-with-smart-app-control) (21-9-2026): pasar a Off u On es «a one-way operation» |
| Solo se activa en instalaciones nuevas | **Ya no lo dice.** Las preguntas frecuentes dicen que las actualizaciones recientes permiten activarlo «without requiring a clean installation» |
| Casi nadie lo tiene encendido | **No hay ninguna cifra** en esas páginas. Dicen que «in most cases Smart App Control will automatically turn on», y que se apaga solo si ve que va a molestar mucho |
| Excepción para un programa | No existe |
| Dónde se mira | Seguridad de Windows → Control de aplicaciones y navegador ([resumen](https://learn.microsoft.com/en-us/windows/apps/develop/smart-app-control/overview)) |

**Cómo detectarlo:** `VerifiedAndReputablePolicyState`, en `HKLM\SYSTEM\CurrentControlSet\Control\CI\Policy`: 0 apagado, 1 activado, 2 en evaluación (valores de la guía para
desarrolladores). En el portátil se lee sin ser administrador y da 0, igual que `(Get-MpComputerStatus).SmartAppControlState`, que da `Off`. No se ha probado con él activado.

**Texto propuesto para el aviso y el README**, solo con lo que está respaldado:

> Windows ha bloqueado Gatcha Force con Smart App Control, una función de Windows 11 que impide abrir programas sin firma que no conoce. Gatcha Force compila parte del juego en tu PC, y esa
> parte no puede llevar firma. Para comprobarlo, abre Seguridad de Windows → Control de aplicaciones y navegador → Smart App Control. No admite excepciones para un solo programa: para jugar
> habría que apagarlo. Es decisión tuya, porque protege todo el PC. Según Microsoft, con las actualizaciones recientes se puede volver a activar sin reinstalar Windows.

## 12. Resultados de la tarea 2 (31-12-2026)

Con `-DGATCHA_RELEASE=ON`, `gatcha-runtime.exe` se compila sin nada del juego y carga el módulo con `--modulo <gg4e08_module.dll>`. Para hacer la DLL en desarrollo:
`cmake -S runtime/module -DGATCHA_MODULE_SHARED=ON …`, con el C generado de un build normal. En el PC del jugador la hará `gatcha-force.exe` (tarea 4), que en Windows aún no se compila.

- **La DLL:** 112,7 MB. Exporta solo las 7 funciones `gatcha_module_*` y solo pide `KERNEL32` y el UCRT, que vienen con Windows.
- **Imagen:** los mismos diez fotogramas del apartado 11, con D3D12: 10 de 10 idénticos a los del build con el módulo dentro.
- **Rutas:** se carga desde `Módulo Łódź 日本`. Las DLL que pida se buscan en su carpeta y en la de Windows, nunca en la carpeta actual.
- **Si no carga, lo explica:** probado con un fichero que no existe, uno cortado y una DLL que no es el módulo. El bloqueo de Smart App Control tiene su mensaje
  (error `ERROR_SYSTEM_INTEGRITY_POLICY_VIOLATION`), pero **no se ha podido probar**: en el portátil está apagado.

## 13. Resultados de la tarea 3 (31-12-2026)

`python tools/fetch-toolchain.py --plataforma windows` descarga llvm-mingw y ninja con tamaño y SHA-256 fijos y deja en `build/deps/toolchain-windows` solo lo que hace
falta: **143 MB, 53,4 MB comprimido en `.zip`**. Son 172 ficheros de llvm-mingw, `ninja.exe` y las licencias. Montado desde Windows y desde Linux sale idéntico.

- **La lista** sale de `ninja -t deps` (las 151 cabeceras que abre la compilación) y del enlace (13 ficheros). Lleva también los dos `.cfg` de clang: sin ellos busca las bibliotecas
  de GCC y el enlace falla.
- **Aislado:** desde `Ñandú año`, sin nada más que `System32` en el PATH, compila los 351 ficheros y enlaza la DLL en 204 s, con 12 trabajos a la vez en el i7-12800H. El juego
  arranca con ella y presenta 900 fotogramas.
- **Si cambia el módulo o la versión de clang**, hay que rehacer la lista: una cabecera que falte se nota al compilar.
- **Para `gatcha-force.exe` (tarea 4):** `clang-23.exe --target=x86_64-w64-mingw32`, sin `-fPIC`, y al enlazar, `-shared -static -fuse-ld=lld`.

## 14. Resultados de la tarea 4 (31-12-2026)

`gatcha-force.exe` hace en Windows lo mismo que en Linux: `--prepare`, jugar y `--texturas-hd`. Lo que depende del sistema está en `runtime/launcher/platform_windows.cpp` y
`platform_linux.cpp`; lo demás es común.

- **`prepare` de verdad:** release montada a mano en `Ñandú año`, ISO `Gotcha ñ.iso`, datos en `datós` y solo `System32` en el PATH: 276 s, con 13 trabajos porque quedaba poca RAM
  libre, y con más cosas compilando a la vez. No es una medida de velocidad. Repetido, dice que ya está preparado y no recompila.
- **Trabajos:** uno por cada 150 MB de RAM libre tras apartar 256 MB, con un mínimo de 2 y sin pasar de los hilos del procesador (20 compiladores usaban 2,6 GB, apartado 3). Solo en Windows.
- **Cancelar:** si se cierra `gatcha-force.exe`, Windows cierra también lo que haya lanzado. Probado a media compilación: de 9 `clang` y un `ninja` a ninguno.
- **Texturas HD:** arrancan y avanzan desde el lanzador (439 de 1484); no se ha esperado al final.

**Aviso de Smart App Control.** Sale si Windows impide abrir uno de nuestros programas o cargar el módulo, que se comprueba al acabar `prepare` y antes de jugar. Al jugar sale además en
una ventana. Si el bloqueo es de otra directiva (`VerifiedAndReputablePolicyState` no es 1), lo dice y no culpa a Smart App Control. Si algo falla de otra forma con él activado,
se añade que puede ser la causa. **Probado solo con el bloqueo simulado** en una copia del código. Si Windows bloquea el propio `gatcha-force.exe`, no llega a ejecutarse nada nuestro y solo
se ve el aviso de Windows: por eso va también en el README (tarea 7).

**Módulo de llvm-mingw contra el de Linux.** `tools/verifica` carga ahora la DLL en Linux (`pe.hpp`) y ejecuta cada tramo con los dos módulos, en el mismo proceso. Demo entera del guion, hasta la lectura 5606 del mando: **167 millones de tramos, 1.224 millones de escrituras y ninguna diferencia**.
Los dos llevan el diario de escrituras, así que no son byte a byte los de la release. `ceil`, `floor`, `trunc`, `fmod` y `fma` las pone Linux en esa prueba; aparte, las del UCRT dan
el resultado exacto en 150.000 casos al azar.

**Imagen contra la GPU de la Deck** (Vulkan, RADV, 1280x800, los diez fotogramas del apartado 11; dos pasadas en la Deck en modo juego):

| Comparación | Resultado |
|---|---|
| Deck contra Deck | 9 de 10 idénticas |
| Deck contra Windows con Vulkan (T600) | Entre el 7 y el 13 % de los píxeles cambia, casi todos en 1 sobre 255. De 2 o más, entre 49 y 977 píxeles en los tres fotogramas mirados (0,1 % como mucho) |
| D3D12 contra Vulkan, en Windows | Iguales salvo 2 píxeles que cambian en 1 y las dos últimas filas (tarea 6) |

En una pasada de la Deck, la captura del fotograma 4700 cambia en 4086 píxeles; la 5100 repite el 4704, porque se tomó antes de que se viera el nuevo.

## 15. Resultados de la tarea 5 (1-1-2027)

`python tools/win/release.py --version <versión>` compila (o aprovecha lo compilado), monta `dist/win/gatcha-force` y deja `dist/GatchaForce-<versión>-Windows-x64.zip`. Se niega a montarlo si falta
o sobra una licencia respecto a `THIRD-PARTY.md`, si algún programa pide una DLL que no va dentro ni es de Windows, o si queda una ruta `C:\Users\…` en nuestros programas.

`0.4.0-prueba.1` (retirada de GitHub; el `.zip` sigue en el portátil), commit `c7c9784`:

| Comprobación | Resultado |
|---|---|
| Tamaño | 82.668.859 bytes; 203 MiB extraído |
| SHA-256 | `7986f3176f44d4dc1f871ad138ff9b7bcd26efd75b1d42a7d6d4679d5b05fec3`, el mismo en el fichero descargado de GitHub |
| `tools/comprueba-release.cpp` contra `main.dol` | 248 ficheros, nada del juego |
| `toolchain/` | Idéntico a los paquetes oficiales |
| Defender del portátil | «found no threats» |
| Extraído en `Peña ñ`, con solo `System32` en el PATH | `prepare` en 202 s; el juego llega al menú principal con D3D12 |

Las licencias de lo que va dentro de Dawn, DXC, SDL3 y nod las saca `dependencias.py` de las mismas fuentes que compila.

**CI.** Los trabajos con MSVC y clang-cl se han cambiado por uno con llvm-mingw, que es el compilador de la release. `build.ps1` sigue admitiendo los otros dos para desarrollar, pero ya no se comprueban en cada commit. La primera pasada, con las dependencias desde cero, tarda 33 min en Windows y 4 min 25 s en Linux
([`c7c9784`](https://github.com/Crosus97/gatcha-force/actions/runs/53188309999)). La caché de las dependencias ocupa 24 MiB. El `.zip` de la CI no es idéntico byte a byte al del portátil (1.853 bytes de diferencia de tamaño); no se ha mirado por qué.

**VirusTotal** (API, 2-1-2027, con permiso del usuario): `GatchaForce-0.4.0-prueba.3-Windows-x64.zip`, SHA-256 `7b785c1360c9d5f2f0aed13633e31632ef51e63c425ef50005db3554e0bf7fcb`.
Ningún motor lo marca como malicioso ni sospechoso: 65 no detectan nada, 7 no admiten ese tipo de fichero y 2 fallaron. Vale para ese fichero; los de la release se escanean aparte.

## 16. Resultados de la tarea 6 (1-1-2027)

**Sin consola.** `gatcha-force.exe`, `gatcha-runtime.exe` y `gatcha-texturas.exe` son programas de ventana, y lo que lanza `gatcha-force.exe` (clang, ninja, DolRecomp) va con
`CREATE_NO_WINDOW`. Quien recoja su salida la sigue recibiendo, como RecompLauncher. Desde una consola, `gatcha-force.exe` escribe en ella. Si nadie ve la salida y algo impide
empezar, sale en una ventana.

**Gráficos.** `graficos` en `[Pantalla]` de `ajustes.ini` (`auto`, `d3d12` o `vulkan`), «Graphics API» en el menú y en la ficha de RecompLauncher. Cambia al volver a abrir el juego.
El esquema de la ficha no permite un ajuste solo para un sistema: en Linux también sale, con «(Windows)» en el nombre, y no hace nada.

**Informes de fallo.** Llevan la versión de Windows, la memoria, la causa con su sitio, los registros del procesador y la pila como `programa.exe+0x1234`. Probado con tres fallos provocados
(`--prueba-fallo acceso|abort|pila`), también con la pila agotada. `release.py` guarda los programas con símbolos en `dist/simbolos/GatchaForce-<versión>.zip`; no se publican, porque llevan rutas
del PC que compila. `python tools/win/pila.py <informe> <símbolos>` dice la función y la línea.

**Fila negra en D3D12.** El juego dibuja 448 de las 480 líneas. Con la resolución automática y una ventana de 800 de alto son 746,67 filas: aurora recorta y copia 747, pero D3D12 no
pinta la fila incompleta. `patches/aurora/0005-d3d12-bordes.patch` amplía el rectángulo a filas enteras, solo en D3D12. Última fila, en el fotograma 4702:

| Ventana | Antes | Ahora |
|---|---|---|
| 1280x730 y 1280x800 | negra | como las de encima |
| 1366x768 | sin medir (con 1280x768, negra) | como las de encima |

**Registros** (`runtime/src/session_log.cpp`, igual en Linux). Cada sesión crea `{data}/logs/AAAA-MM-DD_HH-MM-SS`, con `juego.log`, `rendimiento.csv` y, si falla, `fallo.log`. Con
RecompLauncher `{data}` es `recompdata/`, dentro de la carpeta del juego, y `folders.logs` del manifiesto apunta a `{data}/logs`. Se guardan las 20 últimas.
- **RecompLauncher** busca los `.log` hasta tres carpetas por debajo de la del juego y manda con el informe el más reciente
  ([`own_log`](https://github.com/elripalda/RecompLauncher/blob/0ea6b70/src-tauri/src/lib.rs)): de ahí que el informe se llame `fallo.log` y no `.txt`.
- **Nombre de usuario:** `hide_user` lo cambia por `<user>` en las rutas que escribe el programa y en los mensajes de aurora. La pila de Linux ya no lleva la carpeta. Lo que escriba por su
  cuenta un controlador gráfico no pasa por ahí.

**Aviso al arrancar** (`runtime/src/notice.cpp`, solo se compila en Windows). Sale antes de que empiece el hilo del juego. Se cierra con el mando, el teclado o el ratón, y no vuelve hasta
que cambie la versión (`windows` en `[Avisos]` de `ajustes.ini`). Se vuelve a ver en Extras, «Windows notice». Con guion o semilla no sale; `--aviso ja` lo fuerza en un idioma.

- **Idioma:** el de Windows. Español, inglés, japonés, francés, alemán, italiano, portugués, chino simplificado, coreano y ruso; los demás, también el chino tradicional, en inglés.
- **Dónde informar:** en RecompLauncher, Player Reports → Write a Report, en inglés en todos los idiomas. Debajo, la carpeta de registros de ese jugador.
- **Letra:** la del juego (Droid Sans), con la flecha de Segoe UI. Para japonés, coreano, chino y ruso se lee una de la carpeta de fuentes de Windows: Yu Gothic, Malgun Gothic, Microsoft YaHei y Segoe UI,
  [incluidas en Windows 11](https://learn.microsoft.com/en-us/typography/fonts/windows_11_font_list). No se copia ninguna. Si falta, el aviso sale en inglés.
- **Barra invertida:** en japonés y coreano se ve como ¥ y ₩. Es el dibujo que esas letras de Windows dan a ese carácter.
- **Probado:** los diez idiomas en ventana; a pantalla completa (1920x1080) con D3D12 y Vulkan; y a 640x480.

## 17. Resultados de la tarea 9 en el portátil (2-1-2027)

**Rutas largas.** Windows de fábrica no admite rutas de más de 260 caracteres
([`LongPathsEnabled`](https://learn.microsoft.com/en-us/windows/win32/fileio/maximum-file-path-limitation)). El portátil lo tiene activado, así que el caso normal se ha probado cambiando
`longPathAware` a `false` en el manifiesto de los programas.
- **Antes**, con la carpeta a 190 caracteres, `prepare` fallaba con un error que no se entendía. **Ahora** lo comprueba al empezar y pide moverla a una ruta más corta (`path_too_long`).
- **Límite:** 172 bytes para la carpeta `gatcha-force` si los datos van en `recompdata`, como con RecompLauncher. Se mide en bytes de UTF-8 porque así lo hace ninja: cada «ñ» cuenta por dos.
- **En el límite exacto** (172 bytes, con eñes y espacios): `prepare` termina en 203 s y el juego abre. Con 173, sale el aviso.
- **Sin arreglo nuestro:** si la ruta del propio `gatcha-force.exe` pasa de 260, Windows no lo arranca (error 206). El README recomienda una carpeta corta.

**Texturas HD.** Las 1484 desde cero en 54 s (195 MB), sin nada más en marcha. Si se corta, sigue donde se quedó. En la demo del combate, 94 cargadas y 0 con error, con D3D12 y con Vulkan, y a la vista
la imagen es igual en los dos; con D3D12, jugando desde el lanzador, 59,9 FPS. El registro dice «failed to load texture… is not aligned to 4x4» en unas 60: aurora descarta solo la vista previa
reducida que usa mientras carga la textura entera, que sí entra.

**Actualizar** de `0.4.0-prueba.1` a `0.4.0-prueba.4` con los mismos datos: recompila en 206 s, la partida queda idéntica (MD5) y los ajustes se conservan. La segunda vez no recompila.

**Intel UHD** (controlador 32.0.101.7092), con un build temporal que pide la gráfica de bajo consumo; el normal elige la NVIDIA. La demo del combate se dibuja con D3D12 y con Vulkan, y a la vista es
igual que en la NVIDIA. Con D3D12, resolución x2 y texturas HD, 80 segundos desde el arranque: unos 60 FPS, con dos bajones sueltos a 26.

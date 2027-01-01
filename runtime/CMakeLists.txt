# Runtime nativo de Gatcha Force (docs/RUNTIME-NATIVO.md, sección 17).
# Windows: tools/win/build.ps1 (MSVC o clang-cl, Ninja). Linux: cmake -S runtime -B <dir> -G Ninja.
cmake_minimum_required(VERSION 3.25)
project(gatcha_runtime LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(GATCHA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

# llvm-mingw (la release de Windows; docs/WINDOWS.md): Windows 10 1903 como mínimo y libc++, libunwind y
# winpthread dentro de cada programa. libc++ y abseil esperan con WaitOnAddress (synchronization).
if (MINGW)
  add_compile_definitions(_WIN32_WINNT=0x0A00 WINVER=0x0A00 NTDDI_VERSION=0x0A000007)
  add_link_options(-static)
  link_libraries(synchronization)
endif ()

# --- aurora (lib/aurora, MIT) ----------------------------------------------------------
# GX sobre WebGPU (Dawn), ventana y SDL3, y DVD sobre nod (lo usará el paso 2). Al configurar
# descarga sus dependencias: packaging/THIRD-PARTY.md, sección del runtime nativo.
set(AURORA_ENABLE_GX ON CACHE BOOL "" FORCE)
set(AURORA_ENABLE_DVD ON CACHE BOOL "" FORCE)
set(AURORA_ENABLE_CARD OFF CACHE BOOL "" FORCE)
set(AURORA_ENABLE_THP OFF CACHE BOOL "" FORCE)
set(AURORA_ENABLE_RMLUI OFF CACHE BOOL "" FORCE)
set(AURORA_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
set(AURORA_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
# Se compila una copia con los parches de patches/aurora/.
include(cmake/PatchedCopy.cmake)
gatcha_patched_copy(aurora GATCHA_AURORA_SRC)
add_subdirectory("${GATCHA_AURORA_SRC}" "${CMAKE_BINARY_DIR}/aurora" EXCLUDE_FROM_ALL)

# --- GXRuntime: núcleo de CPU del módulo (third_party/GXRuntime, GPL-3.0-or-later) ------
# El runtime solo necesita sus cabeceras (CPUState y la ABI del módulo). Las fuentes las compila
# el módulo; aquí se compilan también como comprobación de la copia en cada plataforma.
add_library(gxruntime_headers INTERFACE)
target_include_directories(gxruntime_headers INTERFACE third_party/GXRuntime/include)

add_library(gxruntime_check STATIC
  third_party/GXRuntime/src/core/cpu.c
  third_party/GXRuntime/src/core/cpu_exception.c
  third_party/GXRuntime/src/core/cpu_interpreter.c
  third_party/GXRuntime/src/core/cpu_interpreter_float.c
  third_party/GXRuntime/src/core/cpu_interpreter_integer.c
  third_party/GXRuntime/src/core/cpu_interpreter_table.c)
target_include_directories(gxruntime_check PRIVATE third_party/GXRuntime/include third_party/GXRuntime/src)
target_link_libraries(gxruntime_check PUBLIC gxruntime_headers)
# Como en el módulo de GameCube (docs/RUNTIME-NATIVO.md, 16.3: parche 0001)
target_compile_definitions(gxruntime_check PRIVATE DOLRECOMP_CPU_GEKKO DOLRECOMP_NO_MEM_WRITE_JOURNAL)

# --- Puntos de entrada del SDK (runtime/sdk/GG4E08-hooks.txt) ---------------------------
# La misma lista va a DolRecomp (--entry-hooks) y al runtime (tabla con nombre y paso).
set(GATCHA_HOOKS "${CMAKE_CURRENT_SOURCE_DIR}/sdk/GG4E08-hooks.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${GATCHA_HOOKS}")
file(STRINGS "${GATCHA_HOOKS}" _hook_lines REGEX "^[0-9A-F]+ ")
set(_hooks_inc "")
foreach (_l IN LISTS _hook_lines)
  if (NOT _l MATCHES "^([0-9A-F]+) ([A-Za-z0-9_]+) ([0-9]+)")
    message(FATAL_ERROR "Línea mal formada en ${GATCHA_HOOKS}: ${_l}")
  endif ()
  string(APPEND _hooks_inc "{0x${CMAKE_MATCH_1}u, \"${CMAKE_MATCH_2}\", ${CMAKE_MATCH_3}},\n")
endforeach ()
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/sdk_hooks.inc" CONTENT "${_hooks_inc}")

# --- Disco con nod -------------------------------------------------------------------------
# nod llega con aurora (paquete precompilado); aurora::dvd lo enlaza en su interfaz.
include(cmake/Manifiesto.cmake)
# Sin ventana de consola en Windows. Lo que escriben sigue llegando a quien recoja su salida.
function(gatcha_sin_consola target)
  if (WIN32)
    set_target_properties(${target} PROPERTIES WIN32_EXECUTABLE ON)
    if (MSVC)
      target_link_options(${target} PRIVATE /ENTRY:mainCRTStartup)
    endif ()
  endif ()
endfunction()
add_library(gatcha_disc STATIC src/disc.cpp)
target_include_directories(gatcha_disc PUBLIC src)
target_link_libraries(gatcha_disc PUBLIC aurora::dvd)

# gatcha-dol: saca main.dol del disco para generar el módulo.
add_executable(gatcha-dol tools/gatcha_dol.cpp)
target_link_libraries(gatcha-dol PRIVATE gatcha_disc)
gatcha_manifiesto(gatcha-dol)

# --- Texturas HD (docs/TEXTURAS-HD.md) ------------------------------------------------------
# gatcha-texturas: las saca del disco del jugador. Programa aparte: un fallo suyo no cierra el juego.
find_package(Threads REQUIRED)
include(cmake/Ncnn.cmake)
add_library(bc7enc STATIC third_party/bc7enc/bc7enc.cpp third_party/bc7enc/bc7decomp.cpp)
target_include_directories(bc7enc SYSTEM PUBLIC third_party/bc7enc)
add_library(gatcha_hd STATIC src/texturas/extract.cpp src/texturas/generate.cpp)
target_link_libraries(gatcha_hd PUBLIC gatcha_disc PRIVATE ncnn bc7enc xxHash::xxhash Threads::Threads)
add_executable(gatcha-texturas tools/gatcha_texturas.cpp)
gatcha_sin_consola(gatcha-texturas)
target_link_libraries(gatcha-texturas PRIVATE gatcha_hd)
gatcha_manifiesto(gatcha-texturas)
add_custom_command(TARGET gatcha-texturas POST_BUILD  # los modelos, junto al programa
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/modelos" "$<TARGET_FILE_DIR:gatcha-texturas>/modelos" VERBATIM)
foreach (_t gatcha_hd gatcha-texturas)
  if (MSVC)
    target_compile_options(${_t} PRIVATE /W4 /utf-8)
    target_compile_definitions(${_t} PRIVATE _CRT_SECURE_NO_WARNINGS)
  else ()
    target_compile_options(${_t} PRIVATE -Wall -Wextra)
  endif ()
endforeach ()

# --- Módulo GG4E08 (solo con -DGATCHA_ISO=<imagen del disco del jugador>) ------------------
# 1. DolRecomp con los parches de patches/DolRecomp/ (cmake/DolRecompPatched.cmake).
# 2. gatcha-dol saca main.dol del disco; DolRecomp lo traduce a C con los puntos de entrada.
# 3. runtime/module lo compila (ExternalProject: la lista de chunks se conoce tras el paso 2).
# Todo queda dentro de la carpeta de compilación; nada del juego entra en el repo.
set(GATCHA_ISO "" CACHE FILEPATH "Imagen del disco de Gotcha Force (GG4E08) del jugador")
# Release: el runtime compilado sin nada del juego, que carga el módulo de un fichero aparte. El módulo
# lo genera gatcha-force --prepare en la máquina del jugador (make release).
option(GATCHA_RELEASE "Runtime de la release, con el módulo en una biblioteca aparte" OFF)
# Versión y commit: en el menú, en el registro y en los informes de fallo.
set(GATCHA_RELEASE_VERSION "" CACHE STRING "Versión de la release, como «0.2.0 (beta)»; vacía en desarrollo")
add_custom_target(gatcha_version BYPRODUCTS "${CMAKE_BINARY_DIR}/generated/gatcha_version.hpp"
  COMMAND ${CMAKE_COMMAND} "-DVERSION=${GATCHA_RELEASE_VERSION}" "-DROOT=${GATCHA_ROOT}"
    "-DOUT=${CMAKE_BINARY_DIR}/generated/gatcha_version.hpp" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Version.cmake"
  VERBATIM)
if (GATCHA_RELEASE)
  if (GATCHA_ISO OR NOT CMAKE_SYSTEM_NAME MATCHES "^(Linux|Windows)$")
    message(FATAL_ERROR "GATCHA_RELEASE es para Linux y Windows, y no se usa con GATCHA_ISO")
  endif ()
  include(cmake/DolRecompPatched.cmake)
  add_executable(gatcha-force launcher/main.cpp src/settings.cpp)
  gatcha_sin_consola(gatcha-force)
  target_include_directories(gatcha-force PRIVATE src "${CMAKE_BINARY_DIR}/generated")
  add_dependencies(gatcha-force gatcha_version)
  if (WIN32)
    target_sources(gatcha-force PRIVATE launcher/platform_windows.cpp "${GATCHA_ROOT}/packaging/icono/gatcha-force.rc")
  else ()
    target_sources(gatcha-force PRIVATE launcher/platform_linux.cpp)
    target_link_options(gatcha-force PRIVATE -static-libstdc++ -static-libgcc)
  endif ()
  gatcha_manifiesto(gatcha-force)
  if (MSVC)
    target_compile_options(gatcha-force PRIVATE /W4 /utf-8)
    target_compile_definitions(gatcha-force PRIVATE _CRT_SECURE_NO_WARNINGS)
  else ()
    target_compile_options(gatcha-force PRIVATE -Wall -Wextra)
  endif ()
endif ()
if (GATCHA_ISO)
  if (NOT EXISTS "${GATCHA_ISO}")
    message(FATAL_ERROR "GATCHA_ISO no existe: ${GATCHA_ISO}")
  endif ()
  include(cmake/DolRecompPatched.cmake)

  set(_gen "${CMAKE_BINARY_DIR}/gg4e08")
  cmake_host_system_information(RESULT _cores QUERY NUMBER_OF_LOGICAL_CORES)
  add_custom_command(
    OUTPUT "${_gen}/generated.stamp"
    COMMAND gatcha-dol "${GATCHA_ISO}" "${_gen}/dol"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${_gen}/dolrecomp-output"
    COMMAND "${GATCHA_DOLRECOMP_EXE}" -j${_cores} --backend=c --cpu gekko --gamecube --c-direct-calls
            --c-reduced-entries --entry-hooks "${GATCHA_HOOKS}" "${_gen}/dol/main.dol" "${_gen}/dolrecomp-output"
    COMMAND ${CMAKE_COMMAND} -E touch "${_gen}/generated.stamp"
    DEPENDS gatcha-dol gatcha_dolrecomp "${GATCHA_DOLRECOMP_EXE}" "${GATCHA_HOOKS}" "${GATCHA_ISO}"
    COMMENT "Traduciendo main.dol del disco del jugador con DolRecomp"
    USES_TERMINAL VERBATIM)
  add_custom_target(gg4e08_generate DEPENDS "${_gen}/generated.stamp")

  set(_mod_lib "${_gen}/module-build/${CMAKE_STATIC_LIBRARY_PREFIX}gg4e08_module${CMAKE_STATIC_LIBRARY_SUFFIX}")
  ExternalProject_Add(gg4e08_module_build
    SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/module"
    BINARY_DIR "${_gen}/module-build"
    CMAKE_ARGS
      -DCMAKE_BUILD_TYPE=Release
      -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
      -DGENERATED_DIR=${_gen}/dolrecomp-output/generated
      -DDOL_INFO_DIR=${_gen}/dol
      -DGXRUNTIME_DIR=${CMAKE_CURRENT_SOURCE_DIR}/third_party/GXRuntime
    INSTALL_COMMAND ""
    BUILD_BYPRODUCTS "${_mod_lib}"
    DEPENDS gg4e08_generate
    BUILD_ALWAYS ON
    USES_TERMINAL_BUILD ON)
  add_library(gg4e08_module STATIC IMPORTED)
  set_target_properties(gg4e08_module PROPERTIES IMPORTED_LOCATION "${_mod_lib}")
  add_dependencies(gg4e08_module gg4e08_module_build)
  if (NOT WIN32)
    set_property(TARGET gg4e08_module PROPERTY INTERFACE_LINK_LIBRARIES m)
  endif ()
endif ()

# --- Fuente del sistema (docs/RUNTIME-NATIVO.md, 17.16) ----------------------------------
# El juego lee la fuente ANSI de la ROM del IPL, que no está en la ISO. gatcha-fontgen (propia)
# la genera en formato GameCube a partir de Droid Sans (Apache-2.0); la rasteriza stb_truetype
# (MIT o dominio público). Las dos se descargan con versión y sha256 fijos:
# packaging/THIRD-PARTY.md. La fuente y su licencia van junto al ejecutable.
set(_dl "${CMAKE_BINARY_DIR}/_downloads")
set(_droid_commit bfd28d000f58ed495f01bf5a3c07197413ea84bf)  # google/fonts, padre de a39a2f16
set(_lilita_commit 0b03411188731f960e8fa7064e940407ade0e6d4)  # google/fonts
set(_stb_commit 21866938dc8288aec83f31bb02e655a0d3847cd7)    # nothings/stb
file(DOWNLOAD "https://raw.githubusercontent.com/google/fonts/${_droid_commit}/apache/droidsans/DroidSans.ttf"
     "${_dl}/DroidSans.ttf"
     EXPECTED_HASH SHA256=90f0a053d61ba5042e1c2db00e49584bc8b0d0b3e07fb1609c391b541b0ab4fa)
file(DOWNLOAD "https://raw.githubusercontent.com/google/fonts/${_droid_commit}/apache/droidsans/LICENSE.txt"
     "${_dl}/DroidSans-LICENSE.txt"
     EXPECTED_HASH SHA256=cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30)
# Letra de los avisos: Lilita One (SIL OFL 1.1), sin modificar y con su licencia.
file(DOWNLOAD "https://raw.githubusercontent.com/google/fonts/${_lilita_commit}/ofl/lilitaone/LilitaOne-Regular.ttf"
     "${_dl}/LilitaOne-Regular.ttf"
     EXPECTED_HASH SHA256=f5b641c45c69d772ee4eda687bc9fda411d5cad6b0b45371491da4580cbc8d59)
file(DOWNLOAD "https://raw.githubusercontent.com/google/fonts/${_lilita_commit}/ofl/lilitaone/OFL.txt"
     "${_dl}/LilitaOne-OFL.txt"
     EXPECTED_HASH SHA256=255d5debbb80eb2ea762644311f266a279e8778f00156655a516e2b7781a63e1)
file(DOWNLOAD "https://raw.githubusercontent.com/nothings/stb/${_stb_commit}/stb_truetype.h"
     "${_dl}/stb/stb_truetype.h"
     EXPECTED_HASH SHA256=428cfe93520f2aed5e413a220b0db5bba5b17e2ebe5a64e4a8efa9eeeb67ec5f)
add_executable(gatcha-fontgen tools/fontgen.cpp)
target_include_directories(gatcha-fontgen SYSTEM PRIVATE "${_dl}/stb")
add_custom_command(
  OUTPUT "${CMAKE_BINARY_DIR}/font_ansi.bin" "${CMAKE_BINARY_DIR}/font_ansi-LICENSE.txt" "${CMAKE_BINARY_DIR}/DroidSans.ttf"
         "${CMAKE_BINARY_DIR}/LilitaOne-Regular.ttf" "${CMAKE_BINARY_DIR}/LilitaOne-OFL.txt"
  COMMAND gatcha-fontgen "${_dl}/DroidSans.ttf" "${CMAKE_BINARY_DIR}/font_ansi.bin"
  COMMAND ${CMAKE_COMMAND} -E copy "${_dl}/DroidSans-LICENSE.txt" "${CMAKE_BINARY_DIR}/font_ansi-LICENSE.txt"
  COMMAND ${CMAKE_COMMAND} -E copy "${_dl}/DroidSans.ttf" "${CMAKE_BINARY_DIR}/DroidSans.ttf"  # letra del menú
  COMMAND ${CMAKE_COMMAND} -E copy "${_dl}/LilitaOne-Regular.ttf" "${CMAKE_BINARY_DIR}/LilitaOne-Regular.ttf"  # letra de los avisos
  COMMAND ${CMAKE_COMMAND} -E copy "${_dl}/LilitaOne-OFL.txt" "${CMAKE_BINARY_DIR}/LilitaOne-OFL.txt"
  DEPENDS gatcha-fontgen "${_dl}/DroidSans.ttf"
  COMMENT "Generando la fuente del sistema (Droid Sans, formato GameCube)"
  VERBATIM)
add_custom_target(gatcha_font ALL DEPENDS "${CMAKE_BINARY_DIR}/font_ansi.bin")

# --- Ejecutable ------------------------------------------------------------------------
add_executable(gatcha-runtime src/main.cpp)
gatcha_sin_consola(gatcha-runtime)
target_link_libraries(gatcha-runtime PRIVATE aurora::core aurora::gx aurora::main aurora::pad aurora::vi gxruntime_headers)
add_dependencies(gatcha-runtime gatcha_font)
gatcha_manifiesto(gatcha-runtime)
# Icono: el de la ventana lo carga el runtime de su carpeta; en Windows va además dentro del ejecutable.
add_custom_command(TARGET gatcha-runtime POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
  "${GATCHA_ROOT}/packaging/icono/gatcha-force-512.png" "$<TARGET_FILE_DIR:gatcha-runtime>/gatcha-force.png")
if (WIN32)
  target_sources(gatcha-runtime PRIVATE "${GATCHA_ROOT}/packaging/icono/gatcha-force.rc")
endif ()
if (GATCHA_ISO OR GATCHA_RELEASE)
  target_sources(gatcha-runtime PRIVATE src/guest.cpp src/crash.cpp src/session_log.cpp src/audio_out.cpp src/osd.cpp src/card_ui.cpp src/settings.cpp src/menu.cpp src/menu_input.cpp src/button_map.cpp src/pad_bindings.cpp src/gxbridge.cpp src/video_fields.cpp src/texturas/pack.cpp src/texturas/manifest.cpp src/texturas/generator.cpp src/sdk/format.cpp src/sdk/os.cpp src/sdk/exi.cpp src/sdk/si.cpp src/sdk/alarm.cpp src/sdk/dvd.cpp src/sdk/context.cpp src/sdk/gx.cpp src/sdk/vi.cpp
    src/sdk/audio.cpp src/ax/mixer.cpp src/sdk/pad.cpp src/sdk/card.cpp src/sdk/cardui.cpp src/sdk/option.cpp src/memory_card.cpp src/sdk/table.cpp)
  target_include_directories(gatcha-runtime PRIVATE module "${CMAKE_BINARY_DIR}/generated")
  target_link_libraries(gatcha-runtime PRIVATE gatcha_disc)
  if (WIN32)
    target_sources(gatcha-runtime PRIVATE src/notice.cpp)
  endif ()
  target_compile_definitions(gatcha-runtime PRIVATE GATCHA_HAVE_MODULE=1 "GATCHA_DEFAULT_ISO=\"${GATCHA_ISO}\"")
  add_dependencies(gatcha-runtime gatcha_version)
  if (GATCHA_RELEASE)
    target_sources(gatcha-runtime PRIVATE src/module_loader.cpp)
    target_link_libraries(gatcha-runtime PRIVATE gxruntime_check ${CMAKE_DL_LIBS})
    target_compile_definitions(gatcha-runtime PRIVATE GATCHA_EXTERNAL_MODULE=1)
  else ()
    target_link_libraries(gatcha-runtime PRIVATE gg4e08_module)
  endif ()
endif ()
if (MSVC)
  target_compile_options(gatcha-runtime PRIVATE /W4 /utf-8)
  target_compile_definitions(gatcha-runtime PRIVATE _CRT_SECURE_NO_WARNINGS)  # _wopen y _wfreopen
else ()
  target_compile_options(gatcha-runtime PRIVATE -Wall -Wextra)
endif ()
# Prueba de la tarjeta de memoria con partidas inventadas: no usa la ISO ni aurora.
add_executable(gatcha-prueba-tarjeta EXCLUDE_FROM_ALL "${GATCHA_ROOT}/tools/tarjeta/prueba.cpp" src/memory_card.cpp)
target_include_directories(gatcha-prueba-tarjeta PRIVATE src)
if (MSVC)
  target_compile_options(gatcha-prueba-tarjeta PRIVATE /W4 /utf-8)
else ()
  target_compile_options(gatcha-prueba-tarjeta PRIVATE -Wall -Wextra)
endif ()

# Prueba del fichero de ajustes y del manejo del menú: tampoco usa la ISO ni aurora.
add_executable(gatcha-prueba-video EXCLUDE_FROM_ALL "${GATCHA_ROOT}/tools/video/prueba.cpp" src/video_fields.cpp)
target_include_directories(gatcha-prueba-video PRIVATE src)
add_executable(gatcha-prueba-ajustes EXCLUDE_FROM_ALL "${GATCHA_ROOT}/tools/ajustes/prueba.cpp" src/settings.cpp src/menu_input.cpp src/button_map.cpp src/session_log.cpp src/texturas/manifest.cpp)
target_include_directories(gatcha-prueba-ajustes PRIVATE src)
if (MSVC)
  target_compile_options(gatcha-prueba-ajustes PRIVATE /W4 /utf-8)
else ()
  target_compile_options(gatcha-prueba-ajustes PRIVATE -Wall -Wextra)
endif ()

# En Windows aurora enlaza Dawn y SDL3 como DLL: se copian junto al ejecutable (también las de
# DXC que Dawn carga en tiempo de ejecución).
include("${GATCHA_AURORA_SRC}/cmake/AuroraCopyRuntimeDLLs.cmake")
aurora_copy_runtime_dlls(gatcha-runtime)
aurora_copy_runtime_dlls(gatcha-dol)
aurora_copy_runtime_dlls(gatcha-texturas)

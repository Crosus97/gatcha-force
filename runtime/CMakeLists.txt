# Runtime nativo de Gatcha Force (docs/RUNTIME-NATIVO.md, sección 17).
# Windows: tools/win/build.ps1 (MSVC o clang-cl, Ninja). Linux: cmake -S runtime -B <dir> -G Ninja.
cmake_minimum_required(VERSION 3.25)
project(gatcha_runtime LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(GATCHA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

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
if (NOT EXISTS "${GATCHA_ROOT}/lib/aurora/CMakeLists.txt")
  message(FATAL_ERROR "Falta lib/aurora: git submodule update --init lib/aurora")
endif ()
add_subdirectory("${GATCHA_ROOT}/lib/aurora" "${CMAKE_BINARY_DIR}/aurora" EXCLUDE_FROM_ALL)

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

# --- Ejecutable ------------------------------------------------------------------------
add_executable(gatcha-runtime src/main.cpp)
target_link_libraries(gatcha-runtime PRIVATE aurora::core aurora::gx aurora::main aurora::vi gxruntime_headers)
if (MSVC)
  target_compile_options(gatcha-runtime PRIVATE /W4 /utf-8)
else ()
  target_compile_options(gatcha-runtime PRIVATE -Wall -Wextra)
endif ()
# En Windows aurora enlaza Dawn y SDL3 como DLL: se copian junto al ejecutable (también las de
# DXC que Dawn carga en tiempo de ejecución).
include("${GATCHA_ROOT}/lib/aurora/cmake/AuroraCopyRuntimeDLLs.cmake")
aurora_copy_runtime_dlls(gatcha-runtime)

# Módulo GG4E08: el C que DolRecomp genera a partir del main.dol del jugador, más el núcleo de CPU
# (GXRuntime) y la interfaz con el runtime (module_glue.c). Lo configura y compila el runtime con
# ExternalProject cuando ya existe el C generado (runtime/CMakeLists.txt, GATCHA_ISO).
# Nada de esto se versiona: se genera en la máquina del jugador (CLAUDE.md).
cmake_minimum_required(VERSION 3.25)
project(gg4e08_module C)

set(GENERATED_DIR "" CACHE PATH "Carpeta generated/ de DolRecomp")
set(DOL_INFO_DIR "" CACHE PATH "Carpeta con dol_info.h (gatcha-dol)")
set(GXRUNTIME_DIR "" CACHE PATH "runtime/third_party/GXRuntime")
foreach (_v GENERATED_DIR DOL_INFO_DIR GXRUNTIME_DIR)
  if (NOT IS_DIRECTORY "${${_v}}")
    message(FATAL_ERROR "${_v} no es una carpeta: '${${_v}}'")
  endif ()
endforeach ()

file(GLOB _chunks CONFIGURE_DEPENDS "${GENERATED_DIR}/chunks/*.c")
list(SORT _chunks)
list(LENGTH _chunks _n)
if (_n EQUAL 0)
  message(FATAL_ERROR "No hay chunks en ${GENERATED_DIR}/chunks")
endif ()
message(STATUS "gg4e08: ${_n} chunks")
# La copia de reserva casi no se ejecuta (dolrecomp --c-reduced-entries): con menos optimización compila antes.
file(GLOB _reserve CONFIGURE_DEPENDS "${GENERATED_DIR}/chunks_reserve/*.c")
list(SORT _reserve)
if (MSVC AND CMAKE_C_COMPILER_ID STREQUAL "Clang")
  set_source_files_properties(${_reserve} PROPERTIES COMPILE_OPTIONS "/clang:-O1")
elseif (NOT MSVC)
  set_source_files_properties(${_reserve} PROPERTIES COMPILE_OPTIONS "-O1")
endif ()

# Como en la release: una biblioteca aparte que el runtime carga con --modulo (GATCHA_RELEASE).
option(GATCHA_MODULE_SHARED "Módulo en una biblioteca aparte" OFF)
if (GATCHA_MODULE_SHARED)
  set(_kind SHARED)
else ()
  set(_kind STATIC)
endif ()
add_library(gg4e08_module ${_kind}
  ${_chunks}
  ${_reserve}
  module_glue.c
  ${GXRUNTIME_DIR}/src/core/cpu.c
  ${GXRUNTIME_DIR}/src/core/cpu_exception.c
  ${GXRUNTIME_DIR}/src/core/cpu_interpreter.c
  ${GXRUNTIME_DIR}/src/core/cpu_interpreter_float.c
  ${GXRUNTIME_DIR}/src/core/cpu_interpreter_integer.c
  ${GXRUNTIME_DIR}/src/core/cpu_interpreter_table.c)
target_include_directories(gg4e08_module PRIVATE
  "${GENERATED_DIR}" "${DOL_INFO_DIR}" "${GXRUNTIME_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}")
# Mismas opciones que la release de ModernGekko (src/gatcha-force/main.cpp, build.ninja), para
# comparar con el mismo código: sin diario de escrituras y sin contraer multiplicación y suma
# (la coma flotante tiene que dar lo mismo que en el Gekko).
target_compile_definitions(gg4e08_module PRIVATE
  NDEBUG DOLRECOMP_NO_MEM_WRITE_JOURNAL "DOLRECOMP_CPU_HEADER=\"core/cpu.h\"")
if (MSVC AND CMAKE_C_COMPILER_ID STREQUAL "Clang")
  target_compile_options(gg4e08_module PRIVATE /clang:-ffp-contract=off /clang:-fno-fast-math)
elseif (MSVC)
  target_compile_options(gg4e08_module PRIVATE /fp:precise)
else ()
  target_compile_options(gg4e08_module PRIVATE -ffp-contract=off -fno-fast-math)
endif ()
if (GATCHA_MODULE_SHARED)
  set_target_properties(gg4e08_module PROPERTIES PREFIX "" C_VISIBILITY_PRESET hidden)
  target_compile_definitions(gg4e08_module PRIVATE GATCHA_MODULE_SHARED)
  if (MINGW)
    target_link_options(gg4e08_module PRIVATE -static)  # sin las DLL de llvm-mingw
  endif ()
endif ()

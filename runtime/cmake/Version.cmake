# Escribe la cabecera con la versión y el commit. Se ejecuta en cada compilación (cmake -P) y solo la toca si cambia.
#   VERSION  la de la release («0.2.0 (beta)»); vacía en desarrollo: sale de la última etiqueta, «0.2.0-dev»
#   ROOT     carpeta del repositorio;  OUT  cabecera
cmake_minimum_required(VERSION 3.25)
set(_version "${VERSION}")
set(_commit "")
find_package(Git QUIET)
if (GIT_FOUND)
  execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=7 HEAD WORKING_DIRECTORY "${ROOT}"
    OUTPUT_VARIABLE _commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if (_commit)  # «+»: con cambios sin guardar en git. Los submódulos no cuentan: llevan parches
    execute_process(COMMAND "${GIT_EXECUTABLE}" diff --quiet --ignore-submodules HEAD WORKING_DIRECTORY "${ROOT}"
      RESULT_VARIABLE _dirty ERROR_QUIET)
    if (NOT _dirty EQUAL 0)
      string(APPEND _commit "+")
    endif ()
  endif ()
  if (NOT _version)
    execute_process(COMMAND "${GIT_EXECUTABLE}" describe --tags --abbrev=0 --match "v*" WORKING_DIRECTORY "${ROOT}"
      OUTPUT_VARIABLE _tag OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if (_tag)
      string(REGEX REPLACE "^v" "" _version "${_tag}-dev")
    endif ()
  endif ()
endif ()
if (NOT _version)
  set(_version "dev")
endif ()
if (NOT _commit)
  set(_commit "unknown")
endif ()
file(CONFIGURE OUTPUT "${OUT}" CONTENT "#pragma once
#define GATCHA_VERSION \"@_version@\"
#define GATCHA_COMMIT \"@_commit@\"
" @ONLY)

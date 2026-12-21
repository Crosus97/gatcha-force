# DolRecomp con los parches de patches/DolRecomp/*.patch, como herramienta del host.
#
# Al configurar se copian los fuentes de lib/DolRecomp a <build>/dolrecomp-src y se aplican los
# parches en orden con `git apply` (lib/ no se toca nunca: CLAUDE.md). La copia se rehace si
# cambia un parche o el commit del submódulo. Después se compila con ExternalProject, con el
# mismo generador y compilador que el runtime.
#
# Resultado: la variable GATCHA_DOLRECOMP_EXE y el destino gatcha_dolrecomp (para DEPENDS).

include(ExternalProject)
find_package(Git REQUIRED)

set(_dr_src_root "${GATCHA_ROOT}/lib/DolRecomp")
if (NOT EXISTS "${_dr_src_root}/CMakeLists.txt")
  message(FATAL_ERROR "Falta lib/DolRecomp: git submodule update --init lib/DolRecomp")
endif ()

file(GLOB _dr_patches LIST_DIRECTORIES false "${GATCHA_ROOT}/patches/DolRecomp/*.patch")
list(SORT _dr_patches)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_dr_patches})

execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_dr_src_root}" rev-parse HEAD
                OUTPUT_VARIABLE _dr_commit OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
set(_dr_identity "${_dr_commit}")
foreach (_p IN LISTS _dr_patches)
  file(SHA256 "${_p}" _h)
  string(APPEND _dr_identity "\n${_h}")
endforeach ()

set(_dr_copy "${CMAKE_BINARY_DIR}/dolrecomp-src")
set(_dr_stamp "${_dr_copy}.identity")
set(_dr_old "")
if (EXISTS "${_dr_stamp}")
  file(READ "${_dr_stamp}" _dr_old)
endif ()
if (NOT _dr_old STREQUAL _dr_identity)
  list(LENGTH _dr_patches _n)
  message(STATUS "gatcha: preparando DolRecomp ${_dr_commit} con ${_n} parches")
  file(REMOVE_RECURSE "${_dr_copy}")
  file(MAKE_DIRECTORY "${_dr_copy}")
  # Solo los ficheros versionados del submódulo en su commit (no su build/ ni nada local).
  set(_tar "${CMAKE_BINARY_DIR}/dolrecomp-src.tar")
  execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_dr_src_root}" archive --format=tar -o "${_tar}" HEAD
                  COMMAND_ERROR_IS_FATAL ANY)
  file(ARCHIVE_EXTRACT INPUT "${_tar}" DESTINATION "${_dr_copy}")
  file(REMOVE "${_tar}")
  foreach (_p IN LISTS _dr_patches)
    # La copia está dentro de build/, que está dentro del repo: sin el techo, git encontraría el
    # repo de Gatcha Force y se saltaría en silencio las rutas del parche ("Skipped patch").
    execute_process(COMMAND ${CMAKE_COMMAND} -E env "GIT_CEILING_DIRECTORIES=${CMAKE_BINARY_DIR}"
                            "${GIT_EXECUTABLE}" apply --verbose --whitespace=nowarn "${_p}"
                    WORKING_DIRECTORY "${_dr_copy}" RESULT_VARIABLE _r ERROR_VARIABLE _e OUTPUT_VARIABLE _o)
    if (NOT _r EQUAL 0 OR "${_e}${_o}" MATCHES "Skipped")
      file(REMOVE_RECURSE "${_dr_copy}")
      message(FATAL_ERROR "El parche ${_p} no aplica sobre lib/DolRecomp ${_dr_commit}:\n${_e}")
    endif ()
    message(STATUS "gatcha: parche aplicado: ${_p}")
  endforeach ()
  file(WRITE "${_dr_stamp}" "${_dr_identity}")
endif ()

set(_dr_bin "${CMAKE_BINARY_DIR}/dolrecomp-build")
set(GATCHA_DOLRECOMP_EXE "${_dr_bin}/dolrecomp${CMAKE_EXECUTABLE_SUFFIX}")
ExternalProject_Add(gatcha_dolrecomp
  SOURCE_DIR "${_dr_copy}"
  BINARY_DIR "${_dr_bin}"
  CMAKE_ARGS
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
    -DBUILD_TESTING=OFF
    -DDOLRECOMP_ENABLE_LLVM=OFF
  BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target dolrecomp
  INSTALL_COMMAND ""
  BUILD_BYPRODUCTS "${GATCHA_DOLRECOMP_EXE}"
  # La copia cambia al reconfigurar: que se vuelva a compilar entonces.
  BUILD_ALWAYS ON
  USES_TERMINAL_BUILD ON)

# DolRecomp con los parches de patches/DolRecomp/*.patch, como herramienta del host.
#
# La copia parcheada la hace PatchedCopy.cmake; se compila con ExternalProject, con el mismo
# generador y compilador que el runtime.
#
# Resultado: la variable GATCHA_DOLRECOMP_EXE y el destino gatcha_dolrecomp (para DEPENDS).

include(ExternalProject)
include("${CMAKE_CURRENT_LIST_DIR}/PatchedCopy.cmake")
gatcha_patched_copy(DolRecomp _dr_copy)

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
    "-DCMAKE_PROJECT_INCLUDE=${CMAKE_CURRENT_LIST_DIR}/Manifiesto.cmake"
    -DGATCHA_MANIFIESTO_EN=dolrecomp
  BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target dolrecomp
  INSTALL_COMMAND ""
  BUILD_BYPRODUCTS "${GATCHA_DOLRECOMP_EXE}"
  # La copia cambia al reconfigurar: que se vuelva a compilar entonces.
  BUILD_ALWAYS ON
  USES_TERMINAL_BUILD ON)

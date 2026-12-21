# Mod de ModernGekko que traza llamadas al SDK (ver mod.c). Herramienta de desarrollo: no entra
# en ninguna release. Uso en tools/trazasdk/README.md.
cmake_minimum_required(VERSION 3.20)
project(GatchaTrazaSdk LANGUAGES C)

set(MODERNGEKKO_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../lib/ModernGekko" CACHE PATH
    "Checkout de ModernGekko (solo se usan sus cabeceras públicas)")

# direcciones.txt → trazasdk_direcciones.h
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/direcciones.txt" lineas)
set(cuerpo "")
foreach(linea IN LISTS lineas)
  if(linea MATCHES "^([0-9A-Fa-f]+)[ \t]")
    string(APPEND cuerpo "    0x${CMAKE_MATCH_1}u,\n")
  endif()
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/trazasdk_direcciones.h" CONTENT
     "#include <stdint.h>\nstatic const uint32_t kDirecciones[] = {\n${cuerpo}};\n" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_SOURCE_DIR}/direcciones.txt")

add_library(mod SHARED mod.c)
target_include_directories(mod PRIVATE "${MODERNGEKKO_SOURCE_DIR}/include" "${CMAKE_BINARY_DIR}")
set_target_properties(mod PROPERTIES
    PREFIX ""
    OUTPUT_NAME "mod"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/mods/gatcha_trazasdk.mgm"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/mods/gatcha_trazasdk.mgm")

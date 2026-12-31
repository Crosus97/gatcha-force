# gatcha_manifiesto(<programa>): en Windows, le pone packaging/gatcha-force.manifest (rutas en UTF-8 y de más de
# 260 caracteres). En los demás sistemas no hace nada.
# Con CMAKE_PROJECT_INCLUDE (DolRecompPatched.cmake) y GATCHA_MANIFIESTO_EN=<programa>, se lo pone a un programa de
# otro proyecto sin cambiar sus ficheros.
set(GATCHA_MANIFIESTO_DIR "${CMAKE_CURRENT_LIST_DIR}/../../packaging")

function(gatcha_manifiesto target)
  if (MSVC)
    target_sources(${target} PRIVATE "${GATCHA_MANIFIESTO_DIR}/gatcha-force.manifest")
    # Sin el bloque de permisos que añade link.exe: fundido con el nuestro, Windows no arranca el programa.
    target_link_options(${target} PRIVATE /MANIFESTUAC:NO)
  elseif (WIN32)
    target_sources(${target} PRIVATE "${GATCHA_MANIFIESTO_DIR}/manifiesto.rc")
    set_property(SOURCE "${GATCHA_MANIFIESTO_DIR}/manifiesto.rc" TARGET_DIRECTORY ${target}
      PROPERTY OBJECT_DEPENDS "${GATCHA_MANIFIESTO_DIR}/gatcha-force.manifest")
  endif ()
endfunction()

if (GATCHA_MANIFIESTO_EN AND CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  if (WIN32 AND NOT MSVC)
    enable_language(RC)
  endif ()
  cmake_language(DEFER CALL gatcha_manifiesto "${GATCHA_MANIFIESTO_EN}")
endif ()

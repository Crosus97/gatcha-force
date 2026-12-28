# gatcha_patched_copy(<nombre> <salida>): copia de lib/<nombre> con patches/<nombre>/*.patch.
#
# Al configurar se copian los ficheros versionados del submódulo a <build>/<nombre en
# minúsculas>-src y se aplican los parches en orden con `git apply` (lib/ no se toca nunca:
# CLAUDE.md). La copia se rehace si cambia un parche o el commit del submódulo. <salida> recibe
# la ruta de la copia.

find_package(Git REQUIRED)

function(gatcha_patched_copy name out)
  set(src "${GATCHA_ROOT}/lib/${name}")
  if (NOT EXISTS "${src}/CMakeLists.txt")
    message(FATAL_ERROR "Falta lib/${name}: git submodule update --init lib/${name}")
  endif ()
  file(GLOB patches LIST_DIRECTORIES false "${GATCHA_ROOT}/patches/${name}/*.patch")
  list(SORT patches)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${patches})

  execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${src}" rev-parse HEAD
                  OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  set(identity "${commit}")
  foreach (p IN LISTS patches)
    file(SHA256 "${p}" h)
    string(APPEND identity "\n${h}")
  endforeach ()

  string(TOLOWER "${name}" lower)
  set(copy "${CMAKE_BINARY_DIR}/${lower}-src")
  set(stamp "${copy}.identity")
  set(old "")
  if (EXISTS "${stamp}")
    file(READ "${stamp}" old)
  endif ()
  if (NOT old STREQUAL identity)
    list(LENGTH patches n)
    message(STATUS "gatcha: preparando ${name} ${commit} con ${n} parches")
    file(REMOVE_RECURSE "${copy}")
    file(MAKE_DIRECTORY "${copy}")
    # Solo los ficheros versionados del submódulo en su commit (no su build/ ni nada local), con los
    # finales de línea del repositorio: con autocrlf, en Windows los parches no encajarían.
    set(tar "${CMAKE_BINARY_DIR}/${lower}-src.tar")
    execute_process(COMMAND "${GIT_EXECUTABLE}" -c core.autocrlf=false -C "${src}" archive --format=tar -o "${tar}" HEAD
                    COMMAND_ERROR_IS_FATAL ANY)
    file(ARCHIVE_EXTRACT INPUT "${tar}" DESTINATION "${copy}")
    file(REMOVE "${tar}")
    foreach (p IN LISTS patches)
      # La copia está dentro de build/, que está dentro del repo: sin el techo, git encontraría el
      # repo de Gatcha Force y se saltaría en silencio las rutas del parche ("Skipped patch").
      execute_process(COMMAND ${CMAKE_COMMAND} -E env "GIT_CEILING_DIRECTORIES=${CMAKE_BINARY_DIR}"
                              "${GIT_EXECUTABLE}" apply --verbose --whitespace=nowarn "${p}"
                      WORKING_DIRECTORY "${copy}" RESULT_VARIABLE r ERROR_VARIABLE e OUTPUT_VARIABLE o)
      if (NOT r EQUAL 0 OR "${e}${o}" MATCHES "Skipped")
        file(REMOVE_RECURSE "${copy}")
        message(FATAL_ERROR "El parche ${p} no aplica sobre lib/${name} ${commit}:\n${e}")
      endif ()
      message(STATUS "gatcha: parche aplicado: ${p}")
    endforeach ()
    file(WRITE "${stamp}" "${identity}")
  endif ()
  set(${out} "${copy}" PARENT_SCOPE)
endfunction()

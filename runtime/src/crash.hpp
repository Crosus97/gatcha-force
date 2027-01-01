// Informe de fallos: si el juego se cierra por un error, deja fallos/fallo-FECHA.txt en la carpeta de
// datos con la versión, la causa, dónde estaba el código del juego y el final del registro.
#pragma once

#include <filesystem>

struct CPUState;

namespace gatcha::crash {

// `folder`: dónde se guardan los informes. `log`: registro de la sesión, que se copia en ellos. `cpu`:
// registros del juego, que se leen al fallar. Recoge las caídas del programa (señales, excepciones).
void install(const std::filesystem::path& folder, const std::filesystem::path& log, const CPUState* cpu);

// En cada hilo que pueda quedarse sin pila: en Windows le reserva sitio para escribir el informe.
void guard_thread();

// Parada que detecta el propio runtime (Guest::stop). No hace nada sin install().
void report(const char* reason);

}  // namespace gatcha::crash

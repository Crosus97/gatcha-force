// Informe de fallos: si el juego se cierra por un error, deja fallo.log en la carpeta de la sesión
// (session_log.hpp) con la versión, la causa, dónde estaba el código del juego y el final del registro.
#pragma once

#include <filesystem>

struct CPUState;

namespace gatcha::crash {

// `report`: el informe; su carpeta ya existe. `log`: registro de la sesión, que se copia en ellos. `cpu`:
// registros del juego, que se leen al fallar. Recoge las caídas del programa (señales, excepciones).
void install(const std::filesystem::path& report, const std::filesystem::path& log, const CPUState* cpu);

// En cada hilo que pueda quedarse sin pila: le reserva sitio para escribir el informe.
void guard_thread();

// Parada que detecta el propio runtime (Guest::stop). No hace nada sin install().
void report(const char* reason);

}  // namespace gatcha::crash

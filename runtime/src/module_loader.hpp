// Módulo del juego en una biblioteca aparte. En la release el runtime va compilado y el módulo se
// genera en la máquina del jugador a partir de su ISO (gatcha-force --prepare).
#pragma once

#include <string>

namespace gatcha {

// Carga el módulo; después valen las funciones de module/gg4e08_module.h.
bool load_module(const std::string& path, std::string& error);

}  // namespace gatcha

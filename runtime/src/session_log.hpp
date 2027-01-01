// Carpeta de registros de cada sesión: <datos>/logs/AAAA-MM-DD_HH-MM-SS, con juego.log (lo que escribe el programa),
// rendimiento.csv y, si el juego se cierra por un error, fallo.log. RecompLauncher adjunta a sus informes el .log más
// reciente que haya ahí dentro (folders.logs de recomplauncher.json).
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace gatcha {

// Crea la carpeta de esta sesión dentro de `logs` y borra las más antiguas: quedan `keep`, contando la nueva. De las
// viejas solo borra los ficheros que escribe el programa. Vacía si no se puede crear.
std::filesystem::path new_session_folder(const std::filesystem::path& logs, size_t keep = 20);

// El mismo texto sin el nombre de usuario en las rutas: C:\Users\<user>\..., /home/<user>/... Para todo lo que va a un
// registro: los jugadores los adjuntan a informes públicos.
std::string hide_user(std::string_view text);
// La parte que no depende del equipo; `name` es el nombre de usuario, o vacío.
std::string hide_user(std::string_view text, std::string_view name);

}  // namespace gatcha

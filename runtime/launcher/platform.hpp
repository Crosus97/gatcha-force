// Lo que gatcha-force necesita de cada sistema: platform_linux.cpp y platform_windows.cpp.
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace platform {

#ifdef _WIN32
inline constexpr bool kWindows = true;
#else
inline constexpr bool kWindows = false;
#endif

// Antes de escribir nada en la salida.
void start();
// La carpeta de este programa.
std::filesystem::path program_folder();
// ¿Es la ruta de este fichero más larga de lo que admite este Windows? En Linux, nunca.
bool path_too_long(const std::filesystem::path& file);
// ¿Está el sistema en español?
bool spanish();
// Altura de la pantalla más grande conectada, o 0 si no se sabe.
int screen_height();
// Compilaciones a la vez que caben en la memoria libre, o 0 si no hay que limitarlas.
unsigned jobs_for_memory();
// Escribe un argumento de la línea de órdenes que ejecuta ninja: sh en Linux, CreateProcess en Windows.
std::string quote(const std::string& argument);
void set_default_env(const char* name, const std::string& value);

// Ejecuta argv y pasa cada línea de su salida a on_line. Devuelve el código de salida; si no se puede ejecutar, el motivo
// va a on_line y devuelve 127, o kBlocked si lo ha impedido Windows.
inline constexpr int kBlocked = -4551;
int run(const std::vector<std::string>& argv, const std::function<void(const std::string&)>& on_line,
        const std::filesystem::path& cwd = {});
// Deja paso al juego: en Linux lo sustituye y solo vuelve si falla; en Windows espera a que termine. Si no arranca, el
// motivo queda en `error`.
int hand_over(const std::vector<std::string>& argv, std::string& error);

// Control de aplicaciones de Windows (docs/WINDOWS.md, apartado 11). En Linux nunca hay nada bloqueado.
bool smart_app_control_on();
// ¿Impide Windows cargar esta biblioteca?
bool library_blocked(const std::filesystem::path& library);
void show_message(const std::string& text);
// ¿Nadie ve lo que se escribe? En Windows, abierto sin consola y sin que otro programa recoja la salida.
bool silent();

}  // namespace platform

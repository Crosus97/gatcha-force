// SPDX-License-Identifier: GPL-3.0-or-later
// Mandos de gatcha-force: perfil por defecto, atajo de salida, modo de ventana
// y la prueba de mandos (--input-test).
#pragma once

#include <filesystem>
#include <functional>
#include <string>

namespace gatcha {

using LogFn = std::function<void(const std::string&)>;

// Antes de arrancar el juego. Todo se escribe en user_dir ({data}/user):
//  - Config/GCPadNew.ini con el generador de ModernGekko para el primer mando SDL
//    conectado, si no existe o si es uno nuestro y su mando ya no está.
//  - Config/Hotkeys.ini con el atajo de salida (Back + LB, mantener 1 s).
//  - config.ini: controller= y fullscreen según RECOMPLAUNCHER_MODE.
// Si no hay mando, avisa con log y sigue: el juego arranca igual.
void PrepareControllers(const std::filesystem::path& user_dir, const LogFn& log);

// gatcha-force --input-test: lista los mandos y dice a qué control de GameCube
// va cada botón y eje que se pulsa. user_dir puede estar vacío.
int InputTest(const std::filesystem::path& user_dir);

}  // namespace gatcha

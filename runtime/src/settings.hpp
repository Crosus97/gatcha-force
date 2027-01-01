// Ajustes del jugador (docs/MENU-AJUSTES.md): un INI que también escribe RecompLauncher.
#pragma once

#include "option_ui.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace gatcha {

struct Settings {
  enum class Fullscreen { kAuto, kYes, kNo };  // kAuto: lo que pida quien arranca el juego
  uint32_t text_upscale = 0;                   // 0: automático
  uint32_t resolution = 0;                     // veces 640x480; 0: la de la ventana
  Fullscreen fullscreen = Fullscreen::kAuto;
  enum class Graphics { kAuto, kD3d12, kVulkan } graphics = Graphics::kAuto;  // solo en Windows
  std::string notice_seen;     // versión en la que se cerró el aviso de Windows
  bool osd = false;
  bool fps = false;            // solo el contador
  bool vsync = true;
  bool wait_effects = true;    // esperar a los shaders nuevos; si no, lo que los usa falta un momento
  bool hd_textures = false;    // texturas HD (docs/TEXTURAS-HD.md)
  bool hd_pbrify = false;      // modelo: solo PBRify; si no, la mezcla
  uint32_t hd_scale = 0;       // 2 o 4; 0: automática
  GameChoices game;            // sonido y vibración; lo que falta, como lo tenga la partida
};

// auto (0) o un número de 1 a 4.
bool parse_scale(std::string_view text, uint32_t& out);
// auto, d3d12 o vulkan.
bool parse_graphics(std::string_view text, Settings::Graphics& out);

// Lee el fichero. Si falta, valores por defecto. Lo que no vale se ignora y se cuenta en `notices`.
Settings load_settings(const std::filesystem::path& file, std::vector<std::string>& notices);

// Cambia una clave y deja lo demás como está (comentarios, orden y claves desconocidas). Escribe en un temporal que
// después sustituye al bueno.
bool save_setting(const std::filesystem::path& file, std::string_view section, std::string_view key,
                  std::string_view value, std::string& error);

}  // namespace gatcha

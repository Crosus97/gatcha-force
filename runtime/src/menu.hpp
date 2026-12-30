// Menú de ajustes dentro del juego (docs/MENU-AJUSTES.md, fase 2). Todo desde el hilo principal.
#pragma once

#include "settings.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct ImFont;

namespace gatcha {

// Lo que hace el mando con el menú, sin SDL ni ImGui para poder probarlo (tools/ajustes/prueba.cpp).
// Los botones son los bits de PADStatus.button.
class MenuInput {
public:
  using Clock = std::chrono::steady_clock;
  struct Pad {
    uint16_t button = 0;
    bool select = false;  // no existe en el mando de GameCube: el juego no lo ve
    int8_t x = 0, y = 0;
  };
  struct Actions {
    bool toggle = false;  // Select, al soltarlo y sin haber pulsado otro botón mientras tanto
    bool accept = false, back = false;
    int dx = 0, dy = 0;  // un paso; se repite si se mantiene
  };
  // Una lectura del mando. Las acciones, salvo `toggle`, solo salen con el menú abierto.
  Actions update(const Pad& pad, bool open, Clock::time_point now);
  // Tras cada update, con el estado final del menú: lo que puede ver el juego. Con el menú abierto, nada; al
  // cerrarlo, lo que siga pulsado se calla hasta que se suelta.
  struct Gate {
    uint16_t buttons = 0xFFFF;  // máscara de botones que pasan
    bool stick = true;
  };
  Gate gate(const Pad& pad, bool open);

private:
  uint16_t last_ = 0;
  bool select_ = false, select_alone_ = false;
  int dx_ = 0, dy_ = 0;
  Clock::time_point repeat_{};
  bool was_open_ = false, stick_held_ = false;
  uint16_t held_ = 0;
};

class Menu {
public:
  bool open = false;

  // Valores que se están usando. 0 en los dos primeros es automático.
  struct Values {
    uint32_t text_upscale = 0, resolution = 0;
    bool fullscreen = false, osd = false;
    bool hd = false, hd_pbrify = false;
  };
  // Cómo están las texturas HD. Lo rellena el programa en cada vuelta.
  struct Textures {
    enum class Problem { None, NoGpu, NoSpace, Failed };
    bool shown = false;     // hay con qué generarlas, o ya están hechas
    bool can_make = false;
    bool ready = false;     // hay un paquete entero
    bool same = false;      // y es del modelo y el tamaño elegidos
    bool started = false;   // hay uno a medias que se puede seguir
    bool running = false;   // generando: el menú solo deja cancelar
    bool battery = false;
    size_t done = 0, total = 0;
    unsigned scale = 2, missing_mb = 0;
    Problem problem = Problem::None;
  } textures;
  std::function<void()> make_textures, cancel_textures;
  // Salir del juego, ya confirmado. El programa se cierra con el juego parado, para no cortar un guardado.
  std::function<void()> quit;
  // Se llama con cada cambio: la sección, la clave y el valor de ajustes.ini.
  std::function<void(const Values&, const char* section, const char* key, const std::string& value)> changed;

  // Antes de aurora_initialize: idioma del sistema.
  void detect_language();
  // Desde el aviso de aurora que carga las fuentes de ImGui.
  void load_font();
  void act(const MenuInput::Actions& actions, Values& values);
  // Dibuja con ImGui: entre aurora_begin_frame y aurora_end_frame. `auto_text`, la ampliación automática actual.
  void draw(const Values& values, uint32_t auto_text) const;

private:
  std::vector<int> items() const;  // las filas que se ven
  const char* tr(const char* es, const char* en) const { return spanish_ ? es : en; }
  std::string value_text(int item, const Values& values, uint32_t auto_text) const;

  int row_ = 0;
  bool confirm_quit_ = false, quitting_ = false;
  bool spanish_ = false;
  ImFont* font_ = nullptr;
};

}  // namespace gatcha

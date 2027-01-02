// Menú de ajustes (docs/MENU-AJUSTES.md, «El menú dentro de la tele»). Todo desde el hilo principal.
#pragma once

#include "button_map.hpp"
#include "option_ui.hpp"
#include "settings.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

struct ImFont;

namespace gatcha {

// Reasignar botones está hecho, pero sale con «Bring your own controller» (docs/ROADMAP.md). Hasta entonces, «Coming soon».
inline constexpr bool kButtonMapping = false;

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
    bool clear = false;  // Y: quitar un botón asignado
    int dx = 0, dy = 0;  // un paso; se repite si se mantiene
    int channel = 0;     // L, anterior; R o Z (R1), siguiente
  };
  // Una lectura del mando. Las acciones, salvo `toggle`, solo salen con el menú abierto.
  Actions update(const Pad& pad, bool open, Clock::time_point now);
  // Nada de lo que esté pulsado cuenta hasta soltarlo todo: es el botón que se está asignando.
  void swallow() { quiet_ = true; }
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
  Clock::time_point repeat_{}, seen_{};
  bool was_open_ = false, stick_held_ = false, quiet_ = false;
  uint16_t held_ = 0;
};

class Menu {
public:
  using Clock = std::chrono::steady_clock;

  // Valores que se están usando. 0 en los dos primeros es automático.
  struct Values {
    uint32_t text_upscale = 0, resolution = 0;
    bool fullscreen = false, osd = false, fps = false;
    bool vsync = true, wait_effects = true;
    bool hd = false, hd_pbrify = false;
    Settings::Graphics graphics = Settings::Graphics::kAuto;
  };
  Values defaults;     // para restaurar
  bool always_fullscreen = false;  // el modo juego de Steam: no se puede elegir
  std::string graphics_in_use;  // solo en Windows, donde se pueden elegir; vacío, sin esa fila
  std::function<void()> show_notice;  // solo en Windows: vuelve a enseñar el aviso
  GameOptions game;    // sonido y vibración. Lo rellena el programa en cada vuelta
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
  // Botones del jugador 1. Lo rellena el programa mientras wants_buttons(): en [0], el mando; en [1], teclado y ratón.
  struct Buttons {
    bool controller = false;
    std::array<std::array<std::array<std::string, ButtonMap::kSlots>, kPadActions>, 2> names;
  } buttons;
  std::function<std::string(int device, int action, int slot)> clear_button;  // devuelve qué decir
  std::function<void(int device)> reset_buttons;
  struct Slot { int device, action, slot; };
  bool wants_buttons() const { return open() && mapping_; }
  const std::optional<Slot>& listening() const { return listening_; }  // a la espera del botón nuevo
  void heard(std::string message);                                     // ya está, o se ha dejado: qué decir
  // Salir del juego, ya confirmado. El programa se cierra con el juego parado, para no cortar un guardado.
  std::function<void()> quit;
  // Se llama con cada cambio: la sección, la clave y el valor de ajustes.ini.
  std::function<void(const Values&, const char* section, const char* key, const std::string& value)> changed;
  std::function<void(const GameOptions&)> game_changed;
  // Solo en la tele: restaurarlo todo, los créditos, los sonidos y volver al cuarto.
  std::function<void()> game_reset, credits, left;
  std::function<void(OptionUi::Sound)> sound;

  // Encender. En la tele del cuarto, con el juego en marcha detrás; fuera, en su propio marco y con el juego parado.
  void show(bool in_tv);
  void hide();  // sin apagado: para las pruebas
  bool open() const { return state_ != State::Closed; }
  bool in_tv() const { return in_tv_; }
  // Lo que no se puede hacer con el juego en marcha.
  bool needs_pause() const { return open() && (!in_tv_ || quitting_ || textures.running); }

  // Desde el aviso de aurora que carga las fuentes de ImGui. `title`: la de los rótulos.
  void load_font(ImFont* title);
  // Una vez por vuelta, con el mando.
  void act(const MenuInput::Actions& actions, Values& values);
  // Dibuja con ImGui: entre aurora_begin_frame y aurora_end_frame. `auto_text`, la ampliación automática actual.
  void draw(const Values& values, uint32_t auto_text) const;

private:
  enum class State { Closed, Opening, Open, Closing };
  std::vector<int> items() const;  // las filas del canal
  bool confirms(int item) const;   // pide A dos veces
  bool locked(int item) const;     // en gris: se lee, pero no se cambia
  std::string value_text(int item, const Values& values, uint32_t auto_text) const;
  std::string help_text(int item, const Values& values) const;
  void act_buttons(const MenuInput::Actions& actions);
  void restore_picture(Values& values);
  void play(OptionUi::Sound s) const {
    if (in_tv_ && sound)
      sound(s);
  }
  void close();

  State state_ = State::Closed;
  bool in_tv_ = false;
  Clock::time_point since_{}, snow_until_{};
  int channel_ = 0, row_ = 0;
  bool mapping_ = false;  // en la página de los botones
  int device_ = 0, slot_ = 0;
  std::optional<Slot> listening_;
  Clock::time_point listen_until_{};
  std::string message_;
  bool confirm_ = false, quitting_ = false, to_credits_ = false, from_credits_ = false;
  ImFont *font_ = nullptr, *title_ = nullptr;
};

}  // namespace gatcha

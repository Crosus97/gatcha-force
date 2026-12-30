// Mando virtual de SDL para las pruebas (--prueba-mando): recorre el mismo camino que uno de verdad (SDL, aurora,
// menú y juego), al contrario que --guion, que entra ya en PADRead.
#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <string>
#include <vector>

namespace gatcha {

class TestPad {
public:
  // MS:BOTÓN[+BOTÓN][:DURACIÓN],... con los nombres de SDL (a, b, back, start, dpup, rightshoulder...).
  bool parse(const std::string& text) {
    for (size_t pos = 0; pos < text.size();) {
      const size_t end = std::min(text.find(',', pos), text.size());
      const std::string item = text.substr(pos, end - pos);
      pos = end + 1;
      char* p = nullptr;
      Press press;
      press.first = std::strtol(item.c_str(), &p, 10);
      if (p == item.c_str() || *p != ':')
        return false;
      size_t from = size_t(p + 1 - item.c_str());
      const size_t colon = std::min(item.find(':', from), item.size());
      press.last = press.first + (colon < item.size() ? std::strtol(item.c_str() + colon + 1, nullptr, 10) : 100);
      while (from <= colon) {
        const size_t e = std::min(item.find('+', from), colon);
        const SDL_GamepadButton b = SDL_GetGamepadButtonFromString(item.substr(from, e - from).c_str());
        if (b == SDL_GAMEPAD_BUTTON_INVALID)
          return false;
        press.buttons |= 1u << b;
        from = e + 1;
      }
      presses_.push_back(press);
    }
    return !presses_.empty();
  }
  bool active() const { return !presses_.empty(); }
  bool attach() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = kButtons;
    desc.name = "Mando de prueba";
    desc.Rumble = [](void*, Uint16 low, Uint16 high) {
      std::printf("[prueba] vibración del mando: %u %u\n", low, high);
      std::fflush(stdout);
      return true;
    };
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    joystick_ = id ? SDL_OpenJoystick(id) : nullptr;
    if (joystick_)  // los gatillos descansan en el mínimo del eje
      for (int axis : {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER})
        SDL_SetJoystickVirtualAxis(joystick_, axis, SDL_JOYSTICK_AXIS_MIN);
    return joystick_ != nullptr;
  }
  void update() {
    if (!joystick_)
      return;
    // Si la ventana se queda parada, el reloj de las pulsaciones también: ni se pierden ni se alargan.
    const auto at = std::chrono::steady_clock::now();
    clock_ += std::min<std::chrono::nanoseconds>(at - seen_, std::chrono::milliseconds(50));
    seen_ = at;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(clock_).count();
    uint32_t now = 0;
    for (const Press& p : presses_)
      if (ms >= p.first && ms < p.last)
        now |= p.buttons;
    for (int b = 0; b < kButtons; ++b)
      SDL_SetJoystickVirtualButton(joystick_, b, (now >> b & 1u) != 0);
    if (now != last_) {
      std::printf("[prueba] mando a los %lld ms: %06X\n", static_cast<long long>(ms), now);
      std::fflush(stdout);
    }
    last_ = now;
  }

private:
  static constexpr int kButtons = 15;  // hasta la cruceta
  struct Press {
    long first = 0, last = 0;
    uint32_t buttons = 0;
  };
  std::vector<Press> presses_;
  SDL_Joystick* joystick_ = nullptr;
  uint32_t last_ = 0;
  std::chrono::steady_clock::time_point seen_ = std::chrono::steady_clock::now();
  std::chrono::nanoseconds clock_{};
};

}  // namespace gatcha

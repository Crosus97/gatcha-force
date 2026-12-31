// Asignación de botones del jugador 1: el menú (button_map.hpp) sobre los perfiles de aurora, que los guarda en
// config/input.json. Cada mando recuerda la suya. Solo desde el hilo principal.
#pragma once

#include "button_map.hpp"
#include "menu.hpp"

#include <SDL3/SDL.h>

#include <optional>
#include <string>

namespace gatcha::pad_bindings {

enum Device { kController, kKeyboard };

bool connected(int device);
ButtonMap read(int device);
// Cambia una asignación y la guarda. Devuelve lo que hay que decirle al jugador.
std::string assign(int device, int action, int slot, ButtonCode code);
std::string clear(int device, int action, int slot);
void reset(int device);
std::string name(ButtonCode code);

// El botón que se acaba de pulsar en ese aparato, si vale para jugar. `cancel`: Select o Esc.
struct Heard {
  ButtonCode code = 0;
  bool cancel = false, reserved = false;
};
std::optional<Heard> heard(int device, const SDL_Event& event);

// El mando y el teclado tal cual, sin las asignaciones: con esto se maneja el menú, que así no se puede perder.
MenuInput::Pad raw_pad();

}  // namespace gatcha::pad_bindings

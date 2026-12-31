// Qué botones del jugador hacen cada acción del juego: dos por acción (docs/MENU-AJUSTES.md, fase 5). Sin SDL ni aurora, para
// poder probarlo (tools/ajustes/prueba.cpp).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace gatcha {

using std::size_t;

// En el orden del menú. Los nombres son los del mando de GameCube.
enum PadAction { kActionA, kActionB, kActionX, kActionY, kActionR, kActionZ, kActionL, kActionStart, kPadActions };

// 0: ninguno. Si no, el tipo en los 16 bits altos y el número de SDL en los bajos.
using ButtonCode = uint32_t;
enum class ButtonKind : uint32_t { Key = 1, Mouse, Gamepad, Trigger };
constexpr ButtonCode button_code(ButtonKind kind, uint32_t number) { return uint32_t(kind) << 16 | (number & 0xFFFF); }
constexpr ButtonKind button_kind(ButtonCode c) { return ButtonKind(c >> 16); }
constexpr uint32_t button_number(ButtonCode c) { return c & 0xFFFF; }

struct ButtonMap {
  static constexpr int kSlots = 2;
  std::array<std::array<ButtonCode, kSlots>, kPadActions> slot{};

  enum class Result {
    Done,
    Swapped,   // lo usaba `other`, que se queda con el que había aquí
    Taken,     // lo usa `other` y no tiene más: no se cambia nada
  };
  // Ningún botón hace dos cosas y ninguna acción se queda sin botón.
  Result assign(int action, int s, ButtonCode code, int& other);
  bool clear(int action, int s);  // false si es el único
  bool operator==(const ButtonMap&) const = default;

private:
  void compact(int action);
};

}  // namespace gatcha
